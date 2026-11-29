// Timing for the browser version. Two modes:
//
//  'ableton'  - Ableton is the clock master. Each MIDI clock (0xF8, 24 a
//               beat) carries four engine ticks (the engine counts 96 a
//               beat). Genvolve locks on to the clock (a small phase-locked
//               loop: tempo and phase smoothed from the clocks' arrival
//               times) and works the ticks out LOOKAHEAD ms early, so every
//               note goes to Web MIDI with the time it is due, not "now".
//               Start (0xFA), Continue (0xFB, from the Song Position
//               Pointer 0xF2) and Stop (0xFC) start and stop the pattern.
//               Genvolve sends no clock or Start/Stop of its own.
//  'internal' - Genvolve runs its own tempo and, if sendClock is on, sends
//               clock and Start/Stop so Ableton can follow it instead.
//
// Before 2026-11-29 the Ableton mode ran a clock's first tick when the clock
// message reached the page and sent its notes with the clock's own (already
// past) time stamp, so they went out "as soon as possible": late by however
// busy the page was, a few ms here and there. Every step starts on a clock,
// so drums, which sit on steps, wobbled most.
//
// pump(now) must be called every few ms (tick-worker.js does it).

export const LOOKAHEAD = 50;
const AHEAD_CLOCKS = 2;       // ableton: never run more than this many clocks ahead of the last one seen
const PLL_GAIN = 0.25;        // how far a clock's arrival pulls the phase (the rest is the prediction)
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
    this.n = 0;                // ableton: clocks since Start / Continue
    this.ran = 0;              // ableton: engine ticks run since then
    this.anchor = null;        // ableton: smoothed time of clock n
    this.lastSent = 0;         // latest time stamp handed to Web MIDI
    this.spp = 0;
    this.extBpm = 0;
    this.applySync();
  }

  setMode(mode) {
    if (mode === this.mode) return;
    if (this.core.playing()) this.stopAt(performance.now());
    this.mode = mode;
    this.next = null;
    this.applySync();
  }

  setSendClock(on) { this.sendClock = !!on; this.applySync(); }

  applySync() {
    const own = this.mode === 'internal' && this.sendClock;
    this.core.setSync(own, own);
  }

  flush(t) {
    for (const m of this.core.drain()) this.send(m, t);
    if (t > this.lastSent) this.lastSent = t;
  }

  // Stop messages (notes off) go after anything already handed out early,
  // or a note sent ahead would start after its note off and hang.
  stopAt(t) {
    this.core.stop();
    this.flush(Math.max(t, this.lastSent + 0.5));
  }

  // ableton: ms per clock as far as Genvolve knows.
  clockMs() { return this.interval || 60000 / (Math.max(20, this.core.bpm() || 120) * 24); }

  // ableton: when engine tick j (counted from Start) is due.
  tickTime(j) { return this.anchor + (j / TICKS_PER_CLOCK - (this.n - 1)) * this.clockMs(); }

  // How many engine ticks have already run past time t (the page works
  // ahead): a key played at t belongs that many ticks back.
  ticksAhead(t) {
    if (!this.core.playing()) return 0;
    let a = 0;
    if (this.mode === 'ableton') {
      if (this.anchor === null) return 0;
      a = this.ran - ((t - this.anchor) / this.clockMs() + (this.n - 1)) * TICKS_PER_CLOCK;
    } else if (this.next !== null) {
      a = (this.next - t) / (60000 / (Math.max(20, this.core.bpm() || 120) * 96));
    }
    return Math.max(0, Math.min(96, Math.round(a)));
  }

  // ableton: run every tick that is due before now + LOOKAHEAD, but no more
  // than AHEAD_CLOCKS past the last clock, so a stopped Ableton cannot run
  // Genvolve on. A tick already late goes out at once.
  runAhead(now) {
    if (!this.core.playing() || this.anchor === null || this.n < 1) return;
    const limit = (this.n - 1 + AHEAD_CLOCKS) * TICKS_PER_CLOCK;
    const must = (this.n - 1) * TICKS_PER_CLOCK;   // the tick on the clock just seen
    while (this.ran < limit) {
      const due = this.tickTime(this.ran);
      if (this.ran > must && due >= now + LOOKAHEAD) break;
      this.core.tick();
      this.flush(due);
      this.ran++;
    }
  }


  // Internal play/stop (the Play button). In 'ableton' mode Ableton's own
  // transport starts and stops Genvolve.
  togglePlay(now) {
    if (this.mode !== 'internal') return false;
    if (this.core.playing()) { this.stopAt(now); return true; }
    this.core.start();
    this.next = now;
    this.flush(now);
    return true;
  }

  pump(now) {
    if (this.mode === 'ableton' && this.core.playing()) {
      this.next = null;
      if (this.lastClock !== null && now - this.lastClock > LOST_CLOCK_MS) {
        this.stopAt(now);
        this.status = 'lost';
        return;
      }
      this.runAhead(now);
      return;
    }
    // Internal tempo (and, in 'ableton' mode while stopped, the core's
    // housekeeping: auditioned notes ending, modulation).
    if (this.next === null || this.next < now - 100) this.next = now;
    let guard = 0;
    while (this.next < now + LOOKAHEAD && guard++ < 2000) {
      this.core.tick();
      this.flush(this.next);
      this.next += 60000 / (Math.max(20, this.core.bpm() || 120) * 96);   // a bad tempo can never spin this loop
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
      this.n++;
      if (this.anchor === null || this.n === 1) this.anchor = t;
      else {
        const predicted = this.anchor + this.clockMs();
        const err = t - predicted;
        this.anchor = Math.abs(err) > this.clockMs() * 0.75 ? t : predicted + err * PLL_GAIN;
      }
      this.runAhead(t);
    } else if (st === 0xFA) {        // Start: from the top
      if (this.core.playing()) this.stopAt(t);
      this.core.start();
      this.begin(t);
      this.spp = 0;
    } else if (st === 0xFB) {        // Continue: from the Song Position Pointer
      if (this.core.playing()) this.stopAt(t);
      this.core.startAt(this.spp);
      this.begin(t);
    } else if (st === 0xF2 && data.length >= 3) {
      this.spp = data[1] | (data[2] << 7);   // in 1/16 notes
    } else if (st === 0xFC) {
      this.stopAt(t);
    }
  }

  begin(t) {
    this.n = 0;
    this.ran = 0;
    this.anchor = null;
    this.lastClock = t;
    this.status = '';
    this.flush(t);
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
