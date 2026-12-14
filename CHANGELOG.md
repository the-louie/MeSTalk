# Changelog

All notable changes to MeSTalk. The format follows [Keep a Changelog](https://keepachangelog.com/),
and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Sets the Atari's clock (system time and the hardware clock) from the radio's at start-up, when the
  radio's clock has been set. `/tz <hours>` sets the time zone, saved in `MESTALK.INF`.

## [1.0.0] - 2026-12-14

The first release. Tested on a real Mega STE with a XIAO ESP32S3 + Wio-SX1262 running stock MeshCore
v1.17.1 on Modem 2 at 115200 baud.

### Added

- Talks MeshCore's companion protocol to a radio with stock serial companion firmware. Looks for it
  on Modem 2 at 115200, then on Modem 1 at 19200.
- irssi-style windows: F1 control, Public, hashtag channels and private chats; 20 windows (F1-F10,
  Ctrl+F1-F10, Alt+1-0), scrolling, activity list, delivery marks.
- Commands: `/join`, `/part`, `/msg` (`/query`), `/list`, `/names` (`/who`), `/whois`, `/ignore`,
  `/unignore`, `/win`, `/close`, `/clear`, `/lastlog`, `/name` (`/nick`), `/radio`, `/power`, `/advert`,
  `/forget`, `/resetpath`, `/battery`, `/scope`, `/port` (`/reconnect`), `/keys`, `/help`, `/quit`.
- Help key: the command list in a box.
- Flood scope for the whole radio and per channel.
- Keyboard layouts US, UK, German, Italian, Swedish/Finnish, Norwegian and Danish, saved in
  `MESTALK.INF`.
- Keep-alive: notices a radio that stopped answering, and finds it again.
- UTF-8 to and from the Atari character set.
- A 720 KB floppy image that starts MeSTalk at boot.
- The stand-in radio (`utils/sim/companionsim.py`), host tests and 14 tests that run in Hatari.

[1.0.0]: https://github.com/the-louie/MeSTalk/releases/tag/v1.0.0
