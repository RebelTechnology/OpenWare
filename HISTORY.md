Unreleased
----------

* OWL Pedal, Modular: output gain follows the knob in configure mode only once it is turned, and ignores noise

23.1.0
------

* ACDC: fix USB audio input and output: 4 SAI slots, not 8
* USB audio: move only whole frames between the codec and USB
* ACDC, XibecaDevKit: fix USB clock out of tolerance
* USB audio: fix speaker feedback with repeated start-of-frame interrupts
* ACDC, XibecaDevKit: fix patches using the log and power tables stored as resources

23.0.0
------

* USB audio: enable SOF on all boards with speaker feedback
* USB audio: speaker feedback steers the buffer fill
* USB host: accept 512-byte configuration descriptors
* USB MIDI: drop invalid packets
* Update STM32 HAL, CMSIS device headers and USB middleware
* USB host MIDI out: keep unsent bytes, drop output with no device
* MidiBoot: pad the last H7 flash word
* No ADC DMA half-transfer or encoder capture interrupts
* Report a failed RFFT init
* Refuse stored patches larger than patch RAM
* Update CMSIS-DSP to v1.18.0 and CMSIS-Core to v6.4.0
* Noctua and Xibeca marked unmaintained
* USB: fix serial number string
* H7: NULL pointer guard; stop a faulting patch instead of resetting
* Clear the last-program marker on an intentional reset
* Reserve slot 40 for resource numbering
* MidiBoot3: SPI flash on Genius, Lich3 and Magus3
* Fix 7th NOR resource on boards with internal flash
* Fix audio task restart race
* USB MIDI partial packets; SPI flash poll timeouts
* H7: flash write protection readback
* Genius: enable the SAI1 interrupt
* Stop a patch that misses every audio block
* Keep USB audio running when no patch is running
* Fix program change and upload during a store
* Storage: fix memory-mapped writes without internal flash
* Fix parameter and screen buffer out-of-bounds writes
* Fix inverted remote control CC 26
* UART MIDI: restart reception after an error
* Fix periodic glitches in the USB audio IN stream
* MIDI out: don't overwrite unsent data
* H7: mask interrupts during SPI flash reads
* Optional cppcheck static analysis
* Storage: bounded index, corrupt header recovery, defrag fixes
* Fix USB audio IN buffer underflow
* Fix USB sysex overflow and serial MIDI parsing
* Bound sysex uploads to the load buffer
* Fix firmware and bootloader flashing; OWL1 block-size hang
* Fix USB regressions on H7 with the newer HAL
* OWL1: 8 KB FreeRTOS heap; MidiBoot1 BOOT1 pull-up
* Fix BitState button-change loop with an empty state
* Support GCC 13 and later

22.5.0
------

* Fix saving system settings
* Fix Genius DAC range bug
* Fix USBH power initialisation
* Fix USBH device reconnection problem
* Improved USBD Audio host synchronisation
* Fix initialisation bug in Genius/Magus Graphics

22.4.0
------

* Improved Genius CV assignment
* Debounce Genius encoder switches
* Fix USB Host performance in H7 libs (NAK flood)
* Refactor startup code to support system/dfu bootloader
* Unified USB device and host drivers

Known Issues:
* Initialisation bug in Genius/Magus Graphics

22.3.1
------

* Revert ST libraries to prevent USB issues

22.3.0
------

* First public Genius release
* Added CRC checksum to stored resources
* Critical sections protect task swapping
* Fixed 64k size limit in flash storage
* Updated libraries


22.2.2
------

* Updated BioSignals
* Support for AC/DC and XibecaDevKit subprojects
* Configurable audio block size
* Added support for QSPI flash
* Bootloader refactoring
* Bootloader support for listing and deleting resources


22.2.0
------

* Improved USB Audio FIFO allocation
* Refactored Graphics code
* Move screen handling to separate task
* Added patch text/message handlers
* Changed loop/setup callbacks to onLoop and onSetup
* Support for OWL Pedal mk2
* Prevent invalid characters in reported patch names
* Send resource size and checksum with name
* Improved backwards patch compatibility (CCM linked stack)


22.1.rc2
------

* Process USB messages each audio block, before patch runs (or in loop if no patch is loaded)


22.1.rc1
------

* Fix USBD audio sync issues:
* rx asynchronous mode with explicit feedback
* tx asynchronous mode with variable output size
* Fix USBD audio descriptor issues (Windows support)


22.0.0
------

* Prevent rewriting resources and patches
* Provide resource size and CRC with name
* Support SPI flash storage
* Rewritten storage code
* Support for new Witch device

Known Issues:
* USB Host does not support reconnecting devices
* USB Audio might 'click' due to synchronisation with host

21.2.2
------

* Fix mode button and LED issue in Wizard
* Capitalise all USB device names

21.2.1
------

* Change hardware ID for legacy devices to prevent parameter inversion

21.2.0
------

* Display patch slots up to 16 on Lich (in hexadecimal)
* Bootloader flash/lock/unlock functionality
* New Pin class for GPIO handling
* Refactored code with project-specific callbacks
* Magus TRS MIDI output enabled
* Updated Magus LED handling, new LED brightness menu
* Update parameters with MIDI messages from USBH
* USB devices renamed OWL-MAGUS, OWL-WIZARD et c.
* MIDI command to retrieve resource names and sizes
* MIDI command to delete resources


21.1.0
------

* Added MIDI commands for resource SAVE, NAME and DELETE


21.0.0
------

* Updated USB audio driver
* Fix USB audio mic driver Windows support
* Added PATCH_BUTTON_ON/OFF MIDI controls
* Don't raise errors for incomplete SysEx messages (Mac OS)
* Added patch resource support
* Refactor subproject code and Owl class
* Added background tasks
* Created background tasks for MIDI SysEx message batches
* New Magus resource UI


20.10.0
-------

* First public Lich release
* New Library submodule
* Refactored build structure
* Refactored Owl.cpp into subprojects
* Improved USB Host performance

20.9.0
------

* Add USB audio streaming drivers
* New Noctua project
* New Lich project
* New Witch project

20.8.0
------

* Add watchdog support (automatically reset if firmware hangs)

20.7.0
------

* Fix a potential deadlock issue causing the firmware to hang indefinitely on startup (due to disabled interrupts).
* Add encoder sensitivity setting for Magus

20.6.0
------

* Fix an encoder direction reset problem in Magus (thanks to @antisvin)
* Upgrade the supporting CMSIS libraries
* Refactor debug support

20.5.0
------

* Fix longstanding USB Host performance problem (NAK flood).
* First public Magus release

20.4.0
------

* Alchemist and Wizard release
* Fix reset cycle problem caused by erroneous defaul patch

20.3.0
------

* Beta release of OpenWare for OWL Pedal and OWL Modular
* Flexible patch storage with no pre-compiled 'factory' patches

20.2.0
------

* Updates to USB Host implementation, device ID query, code refactor and bug fixes.
* MidiBoot fixed flash erase functions.

20.0.0
------

* First release of the OpenWare firmware as shipped on Alchemist and Wizard Kickstarter rewards
