# The live screen: Hatari (Debian's package) with EmuTOS 1.4 (UK) in a
# virtual X display, served as VNC (port 5900) and noVNC (a browser, port 6080).
FROM debian:trixie-slim
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        hatari python3 xvfb x11vnc novnc websockify curl unzip ca-certificates \
    && rm -rf /var/lib/apt/lists/*
RUN curl -sSL -o /tmp/emutos.zip \
        https://downloads.sourceforge.net/project/emutos/emutos/1.4/emutos-256k-1.4.zip \
    && mkdir -p /opt/emutos \
    && unzip -o -j -q /tmp/emutos.zip emutos-256k-1.4/etos256uk.img -d /opt/emutos \
    && rm /tmp/emutos.zip
