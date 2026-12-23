#!/bin/zsh
# Chrome's window is taller than the picture: at the exact height it sometimes leaves out the lowest strip.
# Renders teaser.html to st-guitar-teaser-1.jpg ... -6.jpg (2160 x 2160; YouTube shows posts as squares).   docs/teaser/make.sh [1 2 ...]
cd "${0:h}"; [ $# = 0 ] && set -- 1 2 3 4 5 6
T=$(mktemp -d)
for i in "$@"; do (
  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --disable-gpu --hide-scrollbars --allow-file-access-from-files --user-data-dir=$T/$i --force-device-scale-factor=2 --window-size=1080,1300 --virtual-time-budget=4000 --screenshot=$T/$i.png "file://$PWD/teaser.html?$i" >/dev/null 2>&1
  ffmpeg -v error -y -i $T/$i.png -vf crop=2160:2160:0:0 -q:v 2 st-guitar-teaser-$i.jpg ) & done; wait
rm -rf $T
