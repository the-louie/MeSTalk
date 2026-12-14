#!/bin/sh
# Builds MeshCore's stock serial companion firmware for the XIAO ESP32S3 +
# Wio-SX1262 (env Xiao_S3_WIO_companion_radio_serial: UART on D6/D7, 115200)
# and copies a flash image for offset 0 to $OUT (docs/connecting.md).
# Usage: tools/build-radio-fw.sh <meshcore git repo> [commit] [out dir]
set -e
repo=$1; rev=${2:-a366955c}; out=${3:-dist/radio}
env=Xiao_S3_WIO_companion_radio_serial
src=build/meshcore-src
rm -rf "$src"; mkdir -p "$src" "$out"
git -C "$repo" archive "$rev" | tar -x -C "$src"
(cd "$src" && nice pio run -e $env && nice pio run -t mergebin -e $env)
ver=$(sed -n 's/.*define FIRMWARE_VERSION "\(.*\)"/\1/p' "$src/examples/companion_radio/MyMesh.h")
cp "$src/.pio/build/$env/firmware-merged.bin" "$out/meshcore-xiao-s3-wio-serial-merged.bin"
cp "$src/.pio/build/$env/firmware.bin" "$out/meshcore-xiao-s3-wio-serial-app.bin"
cat > "$out/README.txt" <<TXT
MeshCore $ver, stock companion firmware with a serial port, for the
XIAO ESP32S3 + Wio-SX1262. Built from upstream MeshCore $rev, env $env:
UART TX on D6 (GPIO 43), RX on D7 (GPIO 44), 115200 baud, 8N1.
Wiring and checks: MeSTalk docs/connecting.md.

First flash (replaces the firmware on the board; image starts at 0x0):
  pip install esptool
  hold B, plug in USB, release B
  esptool --chip esp32s3 write_flash 0x0 meshcore-xiao-s3-wio-serial-merged.bin

Update only the program later:
  esptool --chip esp32s3 write_flash 0x10000 meshcore-xiao-s3-wio-serial-app.bin

SHA-256:
$(cd "$out" && sha256sum meshcore-*.bin)
TXT
echo "$out: MeshCore $ver from $rev"
