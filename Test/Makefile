# Host unit tests: make -C Test
CXX ?= c++
CXXFLAGS = -std=c++17 -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all -I../Source
TESTS = BitStateTest SysexTest FirmwareLoaderTest

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

%: %.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

# Tests that read and write buffers also run with AddressSanitizer.
ASAN = -fsanitize=address,undefined -fno-sanitize-recover=all

build/%.o: ../Source/%.c
	@mkdir -p build
	$(CC) -O1 -Wall -Wextra $(ASAN) -I../Source -c $< -o $@

SysexTest: SysexTest.cpp build/sysex.o
	$(CXX) $(CXXFLAGS) $(ASAN) $^ -o $@

# FirmwareLoaderTest takes the stand-ins in stubs/ before Source/. A quoted
# include is looked up next to the including file first, so the header under
# test is compiled from a copy in build/.
FirmwareLoaderTest: FirmwareLoaderTest.cpp build/sysex.o build/crc32.o build/FirmwareLoader.hpp $(wildcard stubs/*.h)
	$(CXX) -std=c++17 -O1 -Wall -Wextra $(ASAN) -Ibuild -Istubs -I../Source $(filter %.cpp %.o,$^) -o $@

build/FirmwareLoader.hpp: ../Source/FirmwareLoader.hpp
	@mkdir -p build
	cp $< $@

clean:
	rm -rf $(TESTS) build

.PHONY: test clean
