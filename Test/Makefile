# Host unit tests: make -C Test
CXX ?= c++
CXXFLAGS = -std=c++17 -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all -I../Source
TESTS = BitStateTest SysexTest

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

clean:
	rm -rf $(TESTS) build

.PHONY: test clean
