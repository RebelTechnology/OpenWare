/* Host unit test for Source/sysex.c: make -C Test (builds with -fsanitize=address,undefined) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "sysex.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static size_t encodedSize(size_t len){
  return len + (len + 6) / 7;
}

// Encode into a buffer of exactly the returned size: ASan reports any write past it.
static void roundtrip(){
  for(size_t len = 1; len <= 64; ++len){
    std::vector<uint8_t> data(len);
    for(size_t i = 0; i < len; ++i)
      data[i] = (uint8_t)(i * 37 + 0x80 * (i & 1));
    std::vector<uint8_t> sysex(encodedSize(len));
    size_t n = data_to_sysex(data.data(), sysex.data(), len);
    CHECK(n == encodedSize(len));
    for(size_t i = 0; i < n; ++i)
      CHECK(sysex[i] < 0x80);
    std::vector<uint8_t> out(len);
    CHECK(sysex_to_data(sysex.data(), out.data(), n) == len);
    CHECK(out == data);
  }
}

static void empty(){
  uint8_t sysex[1] = {0x5a};
  CHECK(data_to_sysex(sysex, sysex, 0) == 0);
  CHECK(sysex[0] == 0x5a); // nothing written
}

// The chunk size SendResourceTask uses: 203 bytes, a multiple of 7.
static void fullGroups(){
  uint8_t data[203];
  for(size_t i = 0; i < sizeof(data); ++i)
    data[i] = 0xff;
  uint8_t sysex[232 + 1];
  sysex[232] = 0x5a;
  CHECK(data_to_sysex(data, sysex, sizeof(data)) == 232);
  CHECK(sysex[232] == 0x5a); // the byte after the encoded data is untouched
}

int main(){
  empty();
  roundtrip();
  fullGroups();
  printf("SysexTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}

