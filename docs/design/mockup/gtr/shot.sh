cd "$(dirname "$0")"
for n in "$@"; do "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --disable-gpu --hide-scrollbars --user-data-dir="$PWD/.c-$n" --force-device-scale-factor=1.25 --window-size=1600,1018 --virtual-time-budget=6000 --screenshot="$PWD/png/$n.png" "file://$PWD/out/$n.html" >/dev/null 2>&1 & done; wait
