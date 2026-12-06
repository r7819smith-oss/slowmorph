#!/bin/bash
# Genvolve Live: double-click to play the demo set on a MIDI device
# (Digitone, FM1, ...). It lists the devices it can see and asks which one;
# with only one connected it uses that. Ctrl-C stops (all notes off, Stop).

cd "$(dirname "$0")" || exit 1
xattr -dr com.apple.quarantine . 2>/dev/null   # lets macOS run the downloaded program

close() { echo; [ -n "$1" ] && echo "$1"; read -r -p "Press Return to close. " _; exit "${2:-0}"; }

echo "Genvolve Live"
echo
# --list prints " N  NAME   id ID" per device.
# Controllers (Launchpad, Launch Control XL) are not instruments: hide them.
LIST=$(./genvolve-live --list 2>&1 | grep -E '^ *[0-9]+  .* id -?[0-9]+$' \
       | grep -viE 'launchpad|LPPro|LPX|LCXL|launch control')
if [ -z "$LIST" ]; then
    echo "No MIDI device is connected."
    echo "Plug the instrument in with USB, switch it on, and double-click this again."
    close "" 1
fi
N=$(printf '%s\n' "$LIST" | wc -l | tr -d ' ')
echo "MIDI devices this Mac can see:"
printf '%s\n' "$LIST" | sed -E 's/ +id -?[0-9]+$//'
echo
if [ "$N" -eq 1 ]; then
    PICK=1
else
    read -r -p "Type the number of the device to play, then Return: " PICK
fi
LINE=$(printf '%s\n' "$LIST" | awk -v p="$PICK" '$1 == p')
if [ -z "$LINE" ]; then close "No device number $PICK." 1; fi
NAME=$(printf '%s\n' "$LINE" | sed -E 's/^ *[0-9]+  //; s/ +id -?[0-9]+$//')
echo
echo "Playing the demo set on: $NAME (tracks 1-4 on MIDI channels 1-4)"
echo "Press Ctrl-C to stop."
echo
./genvolve-live --demo --out "$NAME"
close "Stopped."
