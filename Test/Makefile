# Host unit tests: make -C Test
# Test binaries and intermediate files go to build/.
CXX ?= c++
CXXFLAGS = -std=c++17 -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all -I../Source
BUILD = build
TESTS = BitStateTest ParameterControllerTest ScreenBufferTest PatchMemoryTest SysexTest FirmwareLoaderTest MidiStreamReaderTest SystemMidiReaderTest StorageTest StorageInternalTest MidiWriterTest UsbAudioFramesTest UsbMidiPacketTest FlashSpiTest

test: $(addprefix $(BUILD)/,$(TESTS))
	@for t in $^; do ./$$t || exit 1; done

$(BUILD):
	@mkdir -p $@

$(BUILD)/%: %.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $< -o $@

# Tests that read and write buffers also run with AddressSanitizer.
ASAN = -fsanitize=address,undefined -fno-sanitize-recover=all

$(BUILD)/%.o: ../Source/%.c | $(BUILD)
	$(CC) -O1 -Wall -Wextra $(ASAN) -I../Source -c $< -o $@

$(BUILD)/SysexTest: SysexTest.cpp $(BUILD)/sysex.o | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) $^ -o $@

# FirmwareLoaderTest takes the stand-ins in stubs/ before Source/. A quoted
# include is looked up next to the including file first, so the header under
# test is compiled from a copy in build/include/.
$(BUILD)/FirmwareLoaderTest: FirmwareLoaderTest.cpp $(BUILD)/sysex.o $(BUILD)/crc32.o $(BUILD)/include/FirmwareLoader.hpp $(wildcard stubs/*.h)
	$(CXX) -std=c++17 -O1 -Wall -Wextra $(ASAN) -I$(BUILD)/include -Istubs -I../Source $(filter %.cpp %.o,$^) -o $@

$(BUILD)/include/FirmwareLoader.hpp: ../Source/FirmwareLoader.hpp
	@mkdir -p $(dir $@)
	cp $< $@

# ParameterController.hpp with Source/'s device.h and errorhandlers.h; stubs/ gives hardware.h.
$(BUILD)/ParameterControllerTest: ParameterControllerTest.cpp ../Source/ParameterController.hpp $(wildcard stubs/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs $< -o $@

# ScreenBuffer.cpp on a mono SSD1309 screen, as Genius (stubs/ gives hardware.h);
# the sanitizers see reads past the font.
$(BUILD)/ScreenBufferTest: ScreenBufferTest.cpp ../Source/ScreenBuffer.cpp ../Source/ScreenBufferMono.cpp ../Source/font.c $(wildcard stubs/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -DSSD1309 -Istubs $(filter %.cpp,$^) -o $@

$(BUILD)/MidiStreamReaderTest: MidiStreamReaderTest.cpp ../Source/MidiStreamReader.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) $^ -o $@

# stubs/hardware.h stands in for a board's hardware.h.
$(BUILD)/SystemMidiReaderTest: SystemMidiReaderTest.cpp ../Source/MidiReader.cpp $(wildcard stubs/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs $(filter %.cpp,$^) -o $@

# stubs-nor/hardware.h stands in for a board with SPI NOR flash storage.
$(BUILD)/StorageTest: StorageTest.cpp ../Source/Storage.cpp $(BUILD)/crc32.o $(wildcard stubs-nor/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs-nor $(filter %.cpp %.o,$^) -o $@

# stubs-nor-int/hardware.h: the same tests on a board that also has internal flash storage.
$(BUILD)/StorageInternalTest: StorageTest.cpp ../Source/Storage.cpp $(BUILD)/crc32.o $(wildcard stubs-nor-int/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs-nor-int $(filter %.cpp %.o,$^) -o $@

# stubs-midi/hardware.h stands in for a board with USB and UART MIDI out.
$(BUILD)/MidiWriterTest: MidiWriterTest.cpp ../Source/MidiWriter.cpp $(wildcard stubs-midi/*.h) | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs-midi $(filter %.cpp,$^) -o $@

# usbd_audio_frames.h: the USB audio packing and IN packet lengths, on its own.
$(BUILD)/UsbAudioFramesTest: UsbAudioFramesTest.cpp ../Source/usbd_audio_frames.h ../Source/CircularBuffer.h | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) $< -o $@

# stubs-spi/hardware.h stands in for a board with SPI NOR flash, its HAL and core registers.
$(BUILD)/flash-spi.o: ../Source/flash-spi.c $(wildcard stubs-spi/*.h) | $(BUILD)
	$(CC) -O1 -Wall -Wextra $(ASAN) -Istubs-spi -I../Source -c $< -o $@

$(BUILD)/FlashSpiTest: FlashSpiTest.cpp $(BUILD)/flash-spi.o | $(BUILD)
	$(CXX) $(CXXFLAGS) $(ASAN) -Istubs-spi $^ -o $@

clean:
	rm -rf $(BUILD)

.PHONY: test clean
