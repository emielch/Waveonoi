#!/bin/sh
# Video of the wall with piano sound.
#   sim/preview.sh <target> <script.mid|demo> <out.mp4> [seconds] [clean]
# The demo pianist is exported to MIDI first, so it can be heard too.
set -e
here=$(dirname "$0")
target=$1 script=$2 out=$3
shift 3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
midi=$script
if [ "$script" = demo ]; then
  midi=$tmp/demo.mid
  "$here/sim" export demo "$midi" ${1:-150} 2>/dev/null
fi
"$here/sim" video "$target" "$script" "$tmp/video.mp4" "$@"
"$here/synth" --render "$midi" "$tmp/sound.wav"
ffmpeg -y -loglevel error -i "$tmp/video.mp4" -i "$tmp/sound.wav" -c:v copy -c:a aac -b:a 192k -shortest "$out"
echo "wrote $out"
