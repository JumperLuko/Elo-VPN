#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# media_samples.sh DIR: one small file of each kind, made with the ffmpeg of this PC
cd "$1" || exit 1
v='-f lavfi -i testsrc2=s=640x360:r=25:d=3' a='-f lavfi -i sine=440:d=3:r=44100'
f() { o=$1; shift; ffmpeg -v error -y "$@" "$o" </dev/null 2>"$o.log" || { echo "no $o: $(head -1 "$o.log")"; rm -f "$o"; }; rm -f "$o.log"; }
x264='-c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 50'
f h264.mp4 $v $a $x264 -bf 2 -c:a aac & f late.mp4 $v $a $x264 -c:a aac -movflags +faststart & f h264.mkv $v $a $x264 -c:a libmp3lame & f hevc.mp4 $v $a -c:v libx265 -preset ultrafast -x265-params log-level=none -tag:v hvc1 -c:a aac &
f ten.mkv $v $a -c:v libx265 -preset ultrafast -x265-params log-level=none -pix_fmt yuv420p10le -c:a flac & f av1.mp4 $v $a -c:v libsvtav1 -preset 12 -svtav1-params progress=0 -c:a aac & f av1.webm $v $a -c:v libsvtav1 -preset 12 -c:a libopus & f vp9.webm $v $a -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -c:a libopus &
f vp8.webm $v $a -c:v libvpx -deadline realtime -cpu-used 8 -c:a libvorbis & f divx.avi $v $a -c:v mpeg4 -q:v 4 -c:a libmp3lame & f win.wmv $v $a -c:v wmv2 -q:v 4 -c:a wmav2 & f old.mpg $v $a -c:v mpeg2video -q:v 4 -c:a mp2 & f tv.ts $v $a $x264 -c:a ac3 & f flash.flv $v $a -c:v flv -q:v 4 -c:a libmp3lame & f theora.ogv $v $a -c:v libtheora -q:v 7 -c:a libvorbis &
f silent.mp4 $v $x264 & f phone.3gp $v $a $x264 -c:a aac -ac 1 & f moving.gif $v -vf fps=10,scale=320:-1 & f moving.apng $v -vf fps=10,scale=320:-1 -plays 0 & f moving.webp $v -vf fps=10,scale=320:-1 -c:v libwebp_anim -loop 0 & wait
f base.mp4 $v $a $x264 -c:a aac; for r in 90 180 270; do f turn$r.mp4 -display_rotation:v:0 -$r -i base.mp4 -c copy; done; rm -f base.mp4
f wide.mp4 -f lavfi -i testsrc2=s=720x576:r=25:d=2 $x264 -aspect 16:9 &
i='-f lavfi -i testsrc2=s=800x500:d=1 -frames:v 1'
f photo.jpg $i -q:v 2 & f photo.png $i & f photo.webp $i -c:v libwebp -quality 90 & f photo.bmp $i & f photo.tiff $i & f photo.avif $i -c:v libsvtav1 -still-picture 1 & f one.gif $i & f clear.png -f lavfi -i color=red@0.5:s=300x200,format=rgba -frames:v 1 &
for e in mp3 ogg opus wav flac m4a aac wma aiff; do f tone.$e $a & done; wait
ls | wc -l
