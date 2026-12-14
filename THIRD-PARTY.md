# Third-party material

MeSTalk's own code is under the MIT licence ([LICENSE](LICENSE)). This page lists what comes from
elsewhere.

| What | Where in this repo | From | Licence |
|---|---|---|---|
| Radio firmware images | `dist/firmware/*.bin` | [MeshCore](https://github.com/meshcore-dev/MeshCore), commit a366955c (v1.17.1), built unchanged | MIT, `dist/firmware/LICENSE-MeshCore.txt` |
| Protocol layouts and behaviour | `atari-prg/src/mcp.*`, `utils/sim/companionsim.py`, `docs/firmware-behaviour.md` | Written from MeshCore's source; no MeshCore code is copied | MeshCore is MIT |
| Keyboard layouts (US, UK, DE, IT, SE, NO) | `atari-prg/src/keytables.h` | Which character each key gives, taken from [EmuTOS](https://github.com/emutos/emutos)'s `bios/keyb_*.h` by `tools/keys/mkkeys.py` | EmuTOS is GPL-2.0. Only the key-to-character facts are used, not EmuTOS code |
| Danish layout | `atari-prg/src/keytables.h` | Thorsten Otto's keyboard reference, <https://tho-otto.m68k.eu/keyboards/> | Facts about the layout |
| EmuTOS ROM image | Downloaded by `toolchain/setup-linux.sh` and `tools/live/Dockerfile`; not in this repo | [EmuTOS](https://emutos.sourceforge.io/) 1.4 | GPL-2.0 |
