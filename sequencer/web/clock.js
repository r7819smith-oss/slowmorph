// Timing for the browser version. Two modes:
//
//  'ableton'  - Ableton is the clock master. Each MIDI clock (0xF8, 24 a
//               beat) runs four engine ticks (the engine counts 96 a beat),
//               the last three spread over the gap to the next clock.
//               Start (0xFA), Continue (0xFB, from the Song Position Pointer
//               0xF2) and Stop (0xFC) start and stop the pattern. Genvolve
//               sends no clock or Start/Stop of its own.
//  'internal' - Genvolve runs its own tempo and, if sendClock is on, sends
//               clock and Start/Stop so Ableton can follow it instead.
//
// Notes are worked out a little ahead of time (LOOKAHEAD ms) and handed to
// Web MIDI with a timestamp, so a busy page does not make them late.
// pump(now) must be called every few ms (tick-worker.js does it).

export const LOOKAHEAD = 40;
const TICKS_PER_CLOCK = 4;
const LOST_CLOCK_MS = 1000;   // Ableton "playing" but no clock this long: stop, so no note hangs

export class Clock {
  constructor(core, send) {
    this.core = core;
    this.send = send;          // send(bytes, timeMs)
    this.mode = 'ableton';
    this.sendClock = true;
    this.next = null;          // internal: time of the next engine tick
    this.lastClock = null;     // ableton: time of the last 0xF8
    this.interval = null;      // ableton: smoothed ms between clocks
    this.clocks = 0;
    this.spp = 0;
    this.extBpm = 0;
    this.applySync();
  }

  setMode(mode) {
    if (mode === this.mode) return;
    if (this.core.playing()) { this.core.stop(); this.flush(performance.now()); }
    this.mode = mode;
    this.next = null;
    this.applySync();
  }

  setSendClock(on) { this.sendClock = !!on; this.applySync(); }

  applySync() {
    const own = this.mode === 'internal' && this.sendClock;
    this.core.setSync(own, own);
  }

  flush(t) { for (const m of this.core.drain()) this.send(m, t); }

  // Internal play/stop (the Play button). In 'ableton' mode Ableton's own
  // transport starts and stops Genvolve.
  togglePlay(now) {
    if (this.mode !== 'internal') return false;
    if (this.core.playing()) this.core.stop(); else { this.core.start(); this.next = now; }
    this.flush(now);
    return true;
  }

  pump(now) {
    if (this.mode === 'ableton' && this.core.playing()) {
      this.next = null;
      if (this.lastClock !== null && now - this.lastClock > LOST_CLOCK_MS) {
        this.core.stop();
        this.flush(now);
        this.status = 'lost';
      }
      return;
    }
    // Internal tempo (and, in 'ableton' mode while stopped, the core's
    // housekeeping: auditioned notes ending, modulation).
    if (this.next === null || this.next < now - 100) this.next = now;
    let guard = 0;
    while (this.next < now + LOOKAHEAD && guard++ < 2000) {
      this.core.tick();
      this.flush(this.next);
      this.next += 60000 / (this.core.bpm() * 96);
    }
  }

  // MIDI from the clock input. data: bytes; t: the event's timeStamp.
  midiIn(data, t) {
    if (this.mode !== 'ableton' || !data.length) return;
    const st = data[0];
    if (st === 0xF8) {
      if (this.lastClock !== null) {
        const d = t - this.lastClock;
        if (d > 1 && d < 250) this.interval = this.interval ? this.interval * 0.85 + d * 0.15 : d;
      }
      this.lastClock = t;
      this.clocks++;
      if (this.interval) this.extBpm = 60000 / (this.interval * 24);
      if (this.clocks % 24 === 0 && this.extBpm) this.core.setBpm(this.extBpm);
      if (!this.core.playing()) return;
      const gap = Math.min(this.interval || 20, 60) / TICKS_PER_CLOCK;
      for (let k = 0; k < TICKS_PER_CLOCK; k++) {
        this.core.tick();
        this.flush(t + k * gap);
      }
    } else if (st === 0xFA) {        // Start: from the top
      if (this.core.playing()) this.core.stop();
      this.flush(t);
      this.core.start();
      this.spp = 0;
      this.lastClock = t;
      this.status = '';
      this.flush(t);
    } else if (st === 0xFB) {        // Continue: from the Song Position Pointer
      if (this.core.playing()) this.core.stop();
      this.flush(t);
      this.core.startAt(this.spp);
      this.lastClock = t;
      this.status = '';
      this.flush(t);
    } else if (st === 0xF2 && data.length >= 3) {
      this.spp = data[1] | (data[2] << 7);   // in 1/16 notes
    } else if (st === 0xFC) {
      this.core.stop();
      this.flush(t);
    }
  }

  // What the header shows about the clock.
  describe(now) {
    if (this.mode === 'internal') return this.sendClock ? 'INTERNAL, SENDING CLOCK' : 'INTERNAL';
    if (this.status === 'lost') return 'ABLETON CLOCK LOST: STOPPED';
    if (this.lastClock === null || now - this.lastClock > LOST_CLOCK_MS)
      return this.core.playing() ? 'WAITING FOR CLOCK' : 'WAITING FOR ABLETON: PRESS PLAY THERE';
    return this.core.playing() ? 'FOLLOWING ABLETON' : 'ABLETON STOPPED';
  }
}
