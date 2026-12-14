MeshCore v1.17.1, stock companion firmware with a serial port, for the
XIAO ESP32S3 + Wio-SX1262. Built from upstream MeshCore a366955c, env Xiao_S3_WIO_companion_radio_serial:
UART TX on D6 (GPIO 43), RX on D7 (GPIO 44), 115200 baud, 8N1.
Wiring and checks: MeSTalk docs/connecting.md.

First flash (replaces the firmware on the board; image starts at 0x0):
  pip install esptool
  hold B, plug in USB, release B
  esptool --chip esp32s3 write_flash 0x0 meshcore-xiao-s3-wio-serial-merged.bin

Update only the program later:
  esptool --chip esp32s3 write_flash 0x10000 meshcore-xiao-s3-wio-serial-app.bin

SHA-256:
8cf32990cf5c02ef85c6ea32a505588ff785ba6d15e4f10aafd8c5482b025e94  meshcore-xiao-s3-wio-serial-app.bin
a695e051beeb695e365cad108de4afb3867aa5c4e45e7c7351c9f597303f7658  meshcore-xiao-s3-wio-serial-merged.bin
