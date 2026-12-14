# Contributing to MeSTalk

Thank you for helping. Bug reports, reports of radios and Ataris that work (or don't), new keyboard
layouts, documentation fixes and code are all welcome.

## Reporting a bug

Open an issue with the bug template. The most useful details:

- the Atari model, TOS version and resolution;
- the radio board, its MeshCore firmware version and build (F1's Radio line shows both);
- the port and speed (F1's Link line);
- what you typed, what you expected and what you saw. A photo of the screen helps.

## Development setup

See [docs/building.md](docs/building.md), including how to get vlink. In short, on Debian 13:

```sh
toolchain/setup-linux.sh
make test
```

`make host-test` and `make py-test` need only a host C compiler and Python 3, so most logic can be
worked on without the cross compiler or the emulator.

## Making a change

1. Fork the repository and make a branch.
2. Keep the change focused: one fix or feature per pull request.
3. Add or update tests:
   - Logic in the pure modules (`mcp`, `chat`, `win`, `settings`, `keys`, `chars`, `sha256`) gets a
     host test in `atari-prg/tests/host/`.
   - Anything that touches TOS, the screen or the serial ports gets a Hatari test in
     `atari-prg/tests/atari/` (see the header of `tools/run-atari-test.sh` for its companion files).
   - A new radio behaviour goes into the stand-in radio and its tests, with a reference to the
     firmware source in `docs/firmware-behaviour.md`.
4. Run `make test`. Every test must pass, and the build has `-Werror`.
5. Update the docs that change: `docs/user-guide.md` for commands and keys, the Help text in
   `atari-prg/src/chat.c` (at most 73 characters a line, so it fits the Help box), and `CHANGELOG.md`
   under an "Unreleased" heading.
6. Open a pull request that says what changed and how you tested it. If you tried it on real hardware,
   say which.

## Code style

- C11 (gnu11), 4-space indents, freestanding: no C library beyond `rt.c`. Use `rt.h` helpers.
- The 68000 faults on word or long access at an odd address. Read multi-byte protocol fields with
  the byte helpers in `le.h`, never through a cast pointer.
- `tools/check-68000.sh` must pass; it runs on every build.
- Keep the pure modules free of TOS calls, so they stay host-testable.
- Comments say why, in plain English.
- Python: standard library only.

## Keyboard layouts

Layouts are generated: add the layout to `tools/keys/mkkeys.py`, regenerate
`atari-prg/src/keytables.h`, add a `keys_map` test, and list the layout in `/keys`'s help line and
the user guide.

## Licence

By contributing you agree that your contribution is released under the MIT licence of this project.

## Code of conduct

This project follows the [code of conduct](CODE_OF_CONDUCT.md).
