#!/bin/sh
# to_handheld_video.sh: makes videos the RG280V's Media screen plays (MPEG-1 at 320 x 240, 25 pictures a second,
# MP2 sound at 32 kHz), so the handheld never decodes anything heavier. Needs ffmpeg.
#   sh to_handheld_video.sh film.mp4 [more files...]     writes film.mpg next to each
# Copy the .mpg files anywhere on the handheld's storage card (a Videos folder is tidy).
for f in "$@"; do
  out="${f%.*}.mpg"
  ffmpeg -hide_banner -loglevel error -y -i "$f" \
    -vf "scale=320:240:force_original_aspect_ratio=decrease,pad=320:240:(ow-iw)/2:(oh-ih)/2,setsar=1" \
    -c:v mpeg1video -b:v 1000k -maxrate 1500k -bufsize 1000k -r 25 -g 25 \
    -c:a mp2 -b:a 160k -ar 32000 -ac 2 -f mpeg "$out" && echo "made $out"
done
