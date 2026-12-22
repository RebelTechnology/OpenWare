# Contributing to OpenWare

For humans and coding agents alike. Keep changes small, tested and described.

## Code structure

- `Source/`: code shared by every device: audio and codecs, MIDI, USB device and host, storage, program manager, UI.
- `<Device>/` (`Genius/`, `Lich3/`, `OwlPedal/`, ...): one project per device: `Makefile`, `Inc/hardware.h`, `Src/` or `Core/`, and the STM32CubeMX `.ioc`.
- `Hardware/`: shared makefiles (`common.mk`, `owl1.mk`, `owl2.mk`, `owl3.mk`, `sources.mk`, per-family `f4.mk`, `h7.mk`, ...) and linker scripts.
- `Libraries/`: submodule (OpenWareLibraries: ST HAL, CMSIS, FreeRTOS, USB middleware). Run `git submodule update --init`.
- `Test/`: native unit tests. `Tools/`: helper scripts.

Shared code switches on feature defines (`USE_CODEC`, `USE_USBD_AUDIO`, `USE_SPI_FLASH`, ...) that each device sets in its `hardware.h`. Prefer a feature define to a device name (`OWL_MODULAR`) in new code.

## Adding a device

1. Copy the closest existing device directory. OWL1 is STM32F4 (`owl1.mk`), OWL2 is STM32F427 (`owl2.mk`), OWL3 is STM32H7 (`owl3.mk`).
2. Configure pins and peripherals in the `.ioc` with STM32CubeMX and regenerate. Hand-written code goes only inside `USER CODE` blocks.
3. In `Inc/hardware.h`, set `HARDWARE_ID` (add it to `Source/hardware_ids.h`), `HARDWARE_VERSION`, `USBD_PRODUCT_STRING_FSHS` and the `USE_*` features. Defaults are in `Source/device.h`.
4. In the `Makefile`, set `PROJECT`, include the platform `.mk`, and add the sources the features need (see `Hardware/sources.mk`).
5. Put device behaviour in `Src/<Device>.cpp` by overriding the weak hooks in `Source/callbacks.cpp` (`onSetup`, `onLoop`, `onChangeMode`, `setLed`, `updateParameters`, ...).
6. Add a target to the top-level `Makefile`, and a `PLATFORM` to the matching `MidiBoot*/Makefile` if the device needs its own bootloader.

## Writing code

- C for drivers and generated code; C++17 for the rest. Builds use `-fno-rtti -fno-exceptions`.
- Allocate statically or at startup, not in running code. No STL containers or strings, no `iostream`. Header-only `<algorithm>` helpers (`std::min`, `std::clamp`) are fine.
- Interrupt handlers are short: copy data, set a flag or notify a task (`...FromISR`), return. Anything slow (flash, I2C, logging, patch loading) runs in a FreeRTOS task or the main loop.
- Interrupts that call FreeRTOS must be at priority 5 (`configMAX_SYSCALL_INTERRUPT_PRIORITY`) or lower. Data shared between an interrupt and a task needs a critical section or a lock-free design, not just `volatile`.
- The audio callback has a hard deadline of one block: no blocking calls in it.
- Follow the style of the file you edit. Report faults through `error()` (`Source/errorhandlers.h`), not by spinning.
- Firmware version: `FIRMWARE_VERSION` in `Source/device.h`.

## Testing

- Build: set `TOOLROOT` to the `arm-none-eabi-gcc` `bin/` directory, then `make all` (or `make <device>`). Every target must build without new warnings. `make cppcheck` runs the optional static analysis.
- Native unit tests: `make -C Test` (host compiler, with sanitizers). Add a test for each fix that can run off target. CI runs `make` and `make -C Test` on every PR.
- Hardware: flash with `make flash` (SWD, OpenOCD) or over MIDI: put the device in its bootloader (sysex `F0 7D 52 7E F7`), send the `.syx` from `make sysex` with FirmwareSender, then reset (`F0 7D 52 7D F7`). Load test patches to RAM rather than storing them.
- Changes to audio, USB or MIDI need a hardware run on at least one affected device, for example a USB audio loopback long enough to catch slow drift (an hour or more). Say in the PR what was run, on which device, firmware and host OS.

## HISTORY.md

- One short line per user-visible change, no PR numbers.
- Newest first, at the top of the current section.
- Between releases, add entries under an `Unreleased` heading at the top; create it if it is missing. A release renames it to the version.

## Pull requests

- Branch from `master`: `fix/...`, `feature/...`, `docs/...` or `chore/...`. One topic per PR.
- Before opening it, read the whole diff, build all targets and run the native tests.
- The description says what changed, why, and how it was tested (builds, unit tests, hardware runs).
- Add a `HISTORY.md` line under `Unreleased` for user-visible changes.

## Releases

1. Rename `Unreleased` in `HISTORY.md` to the version, and set `FIRMWARE_VERSION` in `Source/device.h`, in one commit `vX.Y.Z` merged through a PR.
2. Tag the merge commit `vX.Y.Z` (annotated) and push the tag.
3. Build every published device and bootloader from the tag after `make clean` (incremental builds can miss the version change), and check each image reports the version.
4. Create the GitHub release from the tag, with the `HISTORY.md` section as notes, the firmware `.syx` files, the `MidiBoot-*` `.bin` and `.syx` files, and a `SHA256SUMS` file.
