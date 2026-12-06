# Genvolve Live milestone 2, step 1: Launchpad Pro MK3 test sheet

Build: the newest `genvolve-live-mac-intel` (link in the thread). Mac mini,
FM1 (Loom-8) or any instrument on USB, Launchpad Pro MK3 on USB.
Write PASS or FAIL and a note for each. In Terminal, first:
`cd ~/Downloads/genvolve-live` (or wherever the folder is).

| # | Test | Expected | Result |
|---|---|---|---|
| L1 | Launchpad plugged in. `./genvolve-live --demo --out LOOM` | Terminal shows `Launchpad: Launchpad Pro MK3 LPProMK3 MIDI`; the Launchpad goes dark, then the bottom row lights in 4 colours (T1-T4 red, orange, yellow, green) and columns 1-4 bounce with the notes | |
| L2 | Press the bottom pad of column 2 | T2 goes silent on the FM1; the pad turns dim red and column 2 stops bouncing | |
| L3 | Press it again | T2 plays again; pad back to orange | |
| L4 | Mute all four, then unmute them one by one | each one follows; nothing hangs | |
| L5 | Ctrl-C | all pads go dark, the Launchpad goes back to its normal mode (Session / Note pads work as before) | |
| L6 | Start with the Launchpad unplugged; plug it in after a few seconds | Terminal says the Launchpad is there; within about a second the pads light up and work | |
| L7 | While playing, unplug the Launchpad's USB for 5 s, plug it back | `Launchpad: disconnected, waiting`, then it lights up again; music never stopped | |
| L8 | `./genvolve-live --demo --out LOOM --monitor`, then press: the 4 arrow/top buttons, Shift, Capture MIDI, Setup, one button on the left and on the right, one in each row under the grid | each press prints a line (`button CC 91 down` etc.). Copy the lines here, saying which button each was | |
| L9 | `./genvolve-live --demo --out LOOM --no-launchpad` | the Launchpad is left as it was | |
| L10 | Double-click `Play-Genvolve.command`, pick the FM1 | plays, and the Launchpad works as in L1-L3 | |
