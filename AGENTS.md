# AGENTS.md

Firmware for Rebel Technology OWL devices (STM32 F0/F1/F4/F7/H7), C and C++ built with GNU Make and `arm-none-eabi-gcc`.

Read [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) before changing anything: code structure, adding a device, coding rules, tests, `HISTORY.md`, pull requests and releases. It applies to agents as written.

The short version:
- `make all` builds every target; `make -C Test` runs the native unit tests. Both must pass.
- Don't hand-edit CubeMX-generated code outside `USER CODE` blocks.
- No RTTI, exceptions or STL containers; keep interrupt handlers short.
- Add a one-line `HISTORY.md` entry under `Unreleased` for user-visible changes.
