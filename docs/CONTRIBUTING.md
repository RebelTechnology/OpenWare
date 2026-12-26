# Contributing

For people and coding agents alike, working on the OWL firmware.

## What goes where

- `Source/`: code shared by every device: audio and codecs, MIDI, USB device and host, storage, program manager, UI.
- `<Device>/` (`Genius/`, `Lich3/`, `OwlPedal/`, ...): one project per device: `Makefile`, `Inc/hardware.h`,
  `Src/` or `Core/`, and the STM32CubeMX `.ioc`.
- `Hardware/`: shared makefiles (`common.mk`, `owl1.mk`, `owl2.mk`, `owl3.mk`, `sources.mk`, per-family `f4.mk`,
  `h7.mk`, ...) and linker scripts.
- `MidiBoot1/`, `MidiBoot2/`, `MidiBoot3/`: the MIDI bootloaders, one per platform, with a `PLATFORM` per device.
- `Libraries/`: a submodule, [OpenWareLibraries](https://github.com/RebelTechnology/OpenWareLibraries) (ST HAL,
  CMSIS, FreeRTOS, USB middleware). Run `git submodule update --init`. Changes to it are made there, then pinned here.
- `Test/`: native unit tests. `Tools/`: helper scripts.
- Patches, and `FirmwareSender` for sending firmware over MIDI, come from
  [OwlProgram](https://github.com/RebelTechnology/OwlProgram).

Platforms: OWL1 (STM32F405, `owl1.mk`) is the legacy Pedal and Modular, both built from `OwlPedal/`
(`PLATFORM=Modular`). OWL2 (STM32F427, `owl2.mk`) is the Pedal mkII, Alchemist, Wizard, Magus, Witch and Lich.
OWL3 (STM32H7, `owl3.mk`) is the Genius, Lich3, Magus3 and Xibeca.

Shared code switches on feature defines (`USE_CODEC`, `USE_USBD_AUDIO`, `USE_SPI_FLASH`, ...) that each device sets
in its `hardware.h`. Prefer a feature define to a device name (`OWL_MODULAR`) in new code.

## Adding a device

1. Copy the closest existing device directory on the same platform.
2. Configure pins and peripherals in the `.ioc` with STM32CubeMX and regenerate. Hand-written code goes only inside
   `USER CODE` blocks.
3. In `Inc/hardware.h`, set `HARDWARE_ID` (add it to `Source/hardware_ids.h`), `HARDWARE_VERSION`,
   `USBD_PRODUCT_STRING_FSHS` and the `USE_*` features. Defaults are in `Source/device.h`.
4. In the `Makefile`, set `PROJECT`, include the platform `.mk`, and add the sources the features need (see
   `Hardware/sources.mk`).
5. Put device behaviour in `Src/<Device>.cpp` by overriding the weak hooks in `Source/callbacks.cpp` (`onSetup`,
   `onLoop`, `onChangeMode`, `setLed`, `updateParameters`, ...).
6. Add a target to the top-level `Makefile`, and a `PLATFORM` to the matching `MidiBoot*/Makefile` if the device
   needs its own bootloader.

## Lifecycle

- `main()` (CubeMX) initialises the clocks and peripherals and starts FreeRTOS. The default task then calls
  `setup()` (`Source/callbacks.cpp`: the device, `onSetup()`, USB), and after that calls `loop()` forever. Allocate
  and size everything during start-up.
- The codec's DMA interrupt calls `audioCallback()` once per block. It hands the buffers to the audio task, which
  runs the patch. A patch still running when the next block arrives counts as an overrun.
- Other interrupt handlers (USB, MIDI, ADC, timers) must be short. Slow work (flash, I2C, the screen, patch loading)
  runs in a task or in `loop()`.

## Writing code

- C for drivers and generated code; C++17 for the rest. Builds use `-fno-rtti -fno-exceptions`.
- No STL containers, strings, `std::function` or streams. Header-only `<algorithm>` helpers (`std::min`,
  `std::clamp`) are fine.
- Allocate statically or at start-up, never in an interrupt or the audio callback.
- An interrupt handler copies data, sets a flag or notifies a task (`...FromISR`), and returns.
- Interrupts that call FreeRTOS must have a priority number of 5 or more (`configMAX_SYSCALL_INTERRUPT_PRIORITY`):
  no more urgent than 5. Data shared between an interrupt and a task needs a critical section or a lock-free
  design, not just `volatile`.
- Floats, not doubles: OWL1 and OWL2 have a single-precision FPU only. Write `0.5f`.
- Follow the style of the file you edit. Report faults through `error()` (`Source/errorhandlers.h`), not by
  spinning.
- Firmware version: `FIRMWARE_VERSION` in `Source/device.h`.

## Tests

On the host:

    make all                 # every device and bootloader: what CI builds
    make genius              # one device
    make -C Test             # native unit tests, with sanitizers: what CI runs
    make cppcheck            # optional static analysis

Set `TOOLROOT` to the `arm-none-eabi-gcc` `bin/` directory first. Every target must build without new warnings. Add
a native test for each fix that can run off target, and check that it fails without the fix.

On a device:

    make -C Genius flash     # SWD, with OpenOCD
    make -C Genius sysex     # a .syx for the MIDI bootloader (needs FirmwareSender on PATH)

To flash over MIDI, put the device in its bootloader (sysex `F0 7D 52 7E F7`), send the `.syx`, then reset
(`F0 7D 52 7D F7`). After changing `FIRMWARE_VERSION`, `make clean` first: incremental builds miss it. Load test
patches to RAM rather than storing them, so nothing on the device is replaced.

Changes to audio, USB or MIDI need a run on at least one affected device, for example a USB audio loopback long
enough to catch slow drift (an hour or more). Give the results in the PR: device, firmware, host OS, what was run.

To measure the noise of a device's inputs and outputs, use `Tools/snr.py`: see [SNR.md](SNR.md).

## HISTORY.md

- Newest first, one-line bullets, no PR numbers, as already there.
- Add your line to the top section in the PR that makes the change. If the top section is a released version,
  start a new `Unreleased` section above it.
- Say what changed for a user of the device (added, fixed, removed, renamed), not how. Group related small fixes
  into one line. Library updates get one line, if they change anything a user sees.

## Pull requests

- Branch from `master`: `fix/...`, `feature/...`, `perf/...`, `tests/...`, `docs/...`, `ci/...`.
- One topic a PR. Commit messages: a one-line summary that names the part changed (`Storage: ...`), then, if
  needed, a body saying why.
- A change that needs OpenWareLibraries: its OpenWareLibraries PR first, then the submodule update here, pinned to
  the merged commit.
- Before opening: read the whole diff; `make all` and `make -C Test` pass. The PR says what changed, why, and how it
  was tested.
- PRs are merged with a merge commit, once CI passes and a maintainer approves.

## Releases

Versions are tags `vX.Y.Z` on `master` (e.g. `v23.0.0`).

1. Open a `release/vX.Y.Z` PR that renames the `Unreleased` section of `HISTORY.md` to the version and sets
   `FIRMWARE_VERSION` in `Source/device.h`, in one commit `vX.Y.Z`.
2. Merge it after CI passes.
3. Tag the merge commit (annotated) and push the tag.
4. Build every published device and bootloader from the tag after `make clean`, and check that each image reports
   the version.
5. Publish a GitHub release with that section as its notes, the firmware `.syx` files, the `MidiBoot-*` `.bin`
   and `.syx` files, and a `SHA256SUMS` file:
   `gh release create vX.Y.Z --target <merge commit> --notes-file <section> <files>`.
