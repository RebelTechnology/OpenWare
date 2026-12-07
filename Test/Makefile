# Host unit tests: make -C Test
CXX ?= c++
CXXFLAGS = -std=c++17 -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all -I../Source
TESTS = BitStateTest

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

%: %.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f $(TESTS)

.PHONY: test clean
