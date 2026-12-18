#!/bin/bash
# Record your playing through the Teensy (piano MIDI OUT -> Teensy -> USB),
# as many takes as you like.
#
#   sim/record.sh [name]
#
# Takes are saved as sim/midi/corpus/<name>_1.mid, <name>_2.mid, ...
# (that folder is not in git). After each take you can keep it, throw it
# away and retry, or play it back on the wall (and on the piano, if its
# MIDI IN is connected).
name=${1:-take}
here=$(cd "$(dirname "$0")" && pwd)
dir=$here/midi/corpus
mkdir -p "$dir"

port=$(arecordmidi -l 2>/dev/null | awk '/Teensy/ {print $1; exit}')
if [ -z "$port" ]; then
  echo "Teensy MIDI not found. Is the USB cable in and the firmware running?"
  exit 1
fi

next_file() {
  local n=1
  while [ -e "$dir/${name}_$n.mid" ]; do n=$((n + 1)); done
  echo "$dir/${name}_$n.mid"
}

notes_in() {  # count note-on events with velocity > 0 in a MIDI file
  python3 - "$1" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
n, i, rs = 0, 14, 0
while i + 8 <= len(d) and d[i:i+4] == b'MTrk':
    end = i + 8 + int.from_bytes(d[i+4:i+8], 'big'); j = i + 8
    while j < end:
        while d[j] & 0x80: j += 1
        j += 1
        st = d[j]
        if st == 0xFF:
            j += 2; l = 0
            while True:
                c = d[j]; j += 1; l = (l << 7) | (c & 0x7F)
                if c < 0x80: break
            j += l; continue
        if st & 0x80: rs = st; j += 1
        k = rs & 0xF0
        if k == 0x90 and d[j+1] > 0: n += 1
        j += 1 if k in (0xC0, 0xD0) else 2
    i = end
print(n)
PY
}

echo "Recording from Teensy MIDI ($port)."
while true; do
  file=$(next_file)
  read -r -p "Enter = start recording $(basename "$file"), q = quit: " a
  [ "$a" = q ] && break
  arecordmidi -p "$port" "$file" &
  pid=$!
  echo "Recording... play now. Press Enter when you are done."
  read -r
  kill -INT $pid
  wait $pid 2>/dev/null
  n=$(notes_in "$file" 2>/dev/null || echo 0)
  if [ "$n" = 0 ]; then
    echo "No notes came in. Is the piano's MIDI OUT connected to the Teensy?"
    rm -f "$file"
    continue
  fi
  echo "Saved $(basename "$file"): $n notes."
  while true; do
    read -r -p "Enter = keep it, d = delete it (retry), p = play it back on the wall: " a
    case $a in
      d) rm -f "$file"; echo "Deleted."; break ;;
      p) echo "Playing back (Ctrl+C stops)..."; aplaymidi -p "$port" "$file" ;;
      *) break ;;
    esac
  done
done
