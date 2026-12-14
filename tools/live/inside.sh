#!/bin/sh
# Runs inside the mestalk-live container: virtual display, the stand-in
# radio on Modem 1 at 19200 (Hatari's Modem 2 loses bytes at 115200 in real time), Hatari with MESTALK.PRG, VNC and noVNC. Hatari is
# restarted when it quits. RES = low, med or high.
set -u
RES=${RES:-med}
mkdir -p /work/c /tmp/home && cp /mc/dist/MESTALK.PRG /work/c/
Xvfb :1 -screen 0 1280x880x24 -nolisten tcp >/work/xvfb.log 2>&1 &
sleep 1
x11vnc -display :1 -forever -shared -rfbport 5900 -rfbauth /vncpass -quiet >/work/x11vnc.log 2>&1 &
websockify --web /usr/share/novnc 6080 localhost:5900 >/work/novnc.log 2>&1 &
# FLOPPY=1: boot dist/MESTALK.ST (its AUTO folder starts MeSTalk), as the Gotek does
if [ -n "${FLOPPY:-}" ]; then start="--disk-a /mc/dist/MESTALK.ST"
else start="--harddrive /work/c --auto C:\\MESTALK.PRG"; fi
case "$RES" in high) disp="--monitor mono" ;; *) disp="--monitor rgb --tos-res $RES" ;; esac
while :; do
    rm -f /work/rs-in /work/rs-out
    python3 /mc/utils/sim/companionsim.py --fifo-in /work/rs-in --fifo-out /work/rs-out --baud 19200 \
        >/work/sim.log 2>&1 &
    sim=$!
    for i in $(seq 50); do [ -p /work/rs-in ] && [ -p /work/rs-out ] && break; sleep 0.1; done
    HOME=/tmp/home DISPLAY=:1 SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy \
    hatari --machine megaste --memsize 4 --tos /opt/emutos/etos256uk.img $disp --zoom 2 \
        $start --sound off --confirm-quit false \
        --statusbar true --rs232-in /work/rs-in --rs232-out /work/rs-out >/work/hatari.log 2>&1
    kill $sim 2>/dev/null
    sleep 1
done
