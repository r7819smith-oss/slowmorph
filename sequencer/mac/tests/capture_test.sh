#!/bin/sh
# The live host must send exactly what the handheld's offline renderer sends
# for the same set and number of bars (same engine, same notes, same order);
# only the timestamps differ. Then midicheck checks the live timing.
# Run from sequencer/mac after `make build/genvolve-live build/seq4h-render`.
set -e
B=build
fail=0
msgs() { grep -v '^#' "$1" | cut -d' ' -f2-; }

compare() {   # name, then the set arguments
    name=$1; shift
    ./$B/genvolve-live "$@" --bpm 300 --bars 8 --capture $B/$name-live.cap --quiet 2>$B/$name-live.log
    ./$B/seq4h-render "$@" --bpm 300 --bars 8 --out $B/$name-render.cap
    msgs $B/$name-live.cap > $B/$name-live.msgs
    msgs $B/$name-render.cap > $B/$name-render.msgs
    if cmp -s $B/$name-live.msgs $B/$name-render.msgs; then
        echo "capture $name: $(wc -l < $B/$name-live.msgs) messages match the renderer"
    else
        echo "FAIL capture $name: live host and renderer differ"; diff $B/$name-render.msgs $B/$name-live.msgs | head -20
        fail=1
    fi
}

compare demo --demo
compare ambient --style AMBIENT
compare drums --pattern ../tests/fixtures/drums.pat
compare eight --pattern ../tests/fixtures/eight.pat

# Real-time timing of the live capture (4 bars at 120 BPM = 8 s). With
# LATENESS=report (the macOS CI virtual machine, whose timers stall for up to
# 200 ms) the result is printed but does not fail the run; the message
# comparisons above do not depend on timing and always count.
TOL_MS=${TOL_MS:-2}
MAX_MS=${MAX_MS:-10}
./$B/genvolve-live --demo --bpm 120 --bars 4 --capture $B/timing.cap --quiet 2>$B/timing.log
cat $B/timing.log
if python3 ../tools/midicheck.py $B/timing.cap --bpm 120 --demo --tolerance-ms $TOL_MS --max-ms $MAX_MS; then
    echo "midicheck: live timing OK"
elif [ "$LATENESS" = report ]; then
    echo "midicheck failed on the live capture: reported only (LATENESS=report, VM timers)"
else
    echo "FAIL midicheck on the live capture"; fail=1
fi

# The imported file is only read.
before=$(cksum < ../tests/fixtures/drums.pat)
./$B/genvolve-live --pattern ../tests/fixtures/drums.pat --bars 1 --bpm 300 --capture /dev/null --quiet 2>/dev/null
[ "$before" = "$(cksum < ../tests/fixtures/drums.pat)" ] && echo "import: pattern file unchanged" || { echo "FAIL import changed the file"; fail=1; }

exit $fail
