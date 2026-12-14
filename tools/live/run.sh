#!/bin/sh
# The live screen: MESTALK.PRG in Hatari with the stand-in radio on
# Modem 1 at 19200, watched and typed into over VNC (port 5900) or a browser (noVNC,
# http://<this host>:6080/vnc.html). The VNC password is in
# ~/.config/mestalk-live/vncpass.txt (made on the first run, never in git).
#   tools/live/run.sh [low|med|high]     start (or restart)
#   FLOPPY=1 tools/live/run.sh med   boot dist/MESTALK.ST instead
#   tools/live/run.sh stop
set -eu
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
docker rm -f mestalk-live >/dev/null 2>&1 || true
[ "${1:-}" = stop ] && exit 0
docker build -q -t mestalk-live "$here" >/dev/null
conf="$HOME/.config/mestalk-live"; mkdir -p "$conf"; chmod 700 "$conf"
if [ ! -f "$conf/vncpass.txt" ]; then
    tr -dc 'a-z0-9' </dev/urandom | head -c 8 >"$conf/vncpass.txt"; chmod 600 "$conf/vncpass.txt"
fi
docker run --rm -d --name mestalk-live -p 5900:5900 -p 6080:6080 \
    -v "$root:/mc:ro" -v "$here/inside.sh:/inside.sh:ro" -e RES="${1:-med}" -e FLOPPY="${FLOPPY:-}" \
    --entrypoint sh mestalk-live -c "while [ ! -f /pw ]; do sleep 0.2; done; sleep 0.2; x11vnc -storepasswd \$(cat /pw) /vncpass >/dev/null 2>&1; rm -f /pw; exec sh /inside.sh" >/dev/null
docker cp "$conf/vncpass.txt" mestalk-live:/pw
echo "VNC: $(hostname -I | cut -d' ' -f1):5900   browser: http://$(hostname -I | cut -d' ' -f1):6080/vnc.html"
