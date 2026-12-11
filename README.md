# OpenWare
Firmware for OWL devices

This repository contains firmware source code for several Rebel Technology devices and products, including Wizard, Alchemist and Magus.

Source libraries and drivers are contained in a git submodule. On first git checkout, do:

    git submodule init

To get the latest library version, do:

    git submodule update

To compile a project firmware, set the `TOOLROOT` in `Hardware/common.mk` and build with Gnu Make, either using the top level makefile (try `make help`) or by entering a project subdirectory.

Compiles with arm-gcc-none-eabi cross compiler. Debugging can be done with openocd.

STM32CubeMX `.ioc` files are available in the project subdirectories.

## Static analysis

`make cppcheck` runs [cppcheck](https://cppcheck.sourceforge.io) (optional: `brew install cppcheck`, `apt install cppcheck`) on the projects built by `make all`; in a project subdirectory, `make cppcheck` checks that project only. It analyses the project's own sources, its `Src/` and the `Source/` files it builds, with the build's defines and include paths, and leaves out `Libraries/` and the CubeMX `system_stm32*.c`. `CPPCHECK_ARGS` adds options (`--enable=style`; `--error-exitcode=1` to fail a CI job on a finding), `CPPCHECK_SUPPRESS` lists the checks left out as noise on this code base, `CPPCHECK_PROJECTS` chooses the projects, and `Hardware/cppcheck-suppressions.txt` has the per-file suppressions, including known defects not fixed yet.
