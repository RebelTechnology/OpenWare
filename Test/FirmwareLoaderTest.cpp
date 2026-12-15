/* Host unit test for Source/FirmwareLoader.hpp with the stand-ins in Test/stubs:
 * make -C Test (builds with -fsanitize=address,undefined) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include "FirmwareLoader.hpp"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static const size_t BUFFER_SIZE = 4096;
static std::vector<uint8_t> patchram(BUFFER_SIZE);
uint8_t* test_patchram = patchram.data();
uint8_t* test_patchram_size = (uint8_t*)BUFFER_SIZE;
ProgramManagerStub program;
StorageStub storage;
FirmwareLoader loader;
static std::string lastError;
void error(int8_t, const char* reason){ lastError = reason; }
void setErrorStatus(int8_t){ lastError.clear(); }

typedef std::vector<uint8_t> Bytes;

static Bytes encodeInt(uint32_t v){
  uint8_t be[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  Bytes out(5);
  data_to_sysex(be, out.data(), 4);
  return out;
}

static Bytes encode(const Bytes& data){
  Bytes out(data.size() + (data.size() + 6) / 7);
  out.resize(data_to_sysex((uint8_t*)data.data(), out.data(), data.size()));
  return out;
}

// One upload message as handleFirmwareUpload sees it: 7D 52 10, index, payload.
// It is copied into an exactly sized heap buffer so ASan catches overreads.
static int32_t send(uint32_t index, const Bytes& payload){
  Bytes msg = {0x7d, 0x52, 0x10};
  Bytes idx = encodeInt(index);
  msg.insert(msg.end(), idx.begin(), idx.end());
  msg.insert(msg.end(), payload.begin(), payload.end());
  uint8_t* buf = new uint8_t[msg.size()];
  memcpy(buf, msg.data(), msg.size());
  int32_t ret = loader.handleFirmwareUpload(buf, msg.size());
  delete[] buf;
  return ret;
}

static int32_t sendRaw(const Bytes& msg){
  uint8_t* buf = new uint8_t[msg.size()];
  memcpy(buf, msg.data(), msg.size());
  int32_t ret = loader.handleFirmwareUpload(buf, msg.size());
  delete[] buf;
  return ret;
}

static Bytes makeData(size_t len){
  Bytes d(len);
  for(size_t i = 0; i < len; ++i)
    d[i] = (uint8_t)(i * 13 + 7);
  return d;
}

// Upload data in packages of chunk bytes; returns the last result.
static int32_t upload(const Bytes& data, size_t chunk, uint32_t checksum){
  int32_t ret = send(0, encodeInt(data.size()));
  uint32_t index = 1;
  for(size_t pos = 0; ret == 0 && pos < data.size(); pos += chunk){
    Bytes part(data.begin() + pos, data.begin() + std::min(data.size(), pos + chunk));
    ret = send(index++, encode(part));
  }
  if(ret == 0)
    ret = send(index, encodeInt(checksum));
  return ret;
}

static void validUpload(){
  for(size_t len : {1, 6, 7, 8, 100, 203, 1000}){
    Bytes data = makeData(len);
    int32_t ret = upload(data, 203, crc32(data.data(), data.size(), 0));
    CHECK(ret > 0);
    CHECK(loader.isReady());
    CHECK(loader.getDataSize() == len);
    CHECK(memcmp(loader.getData(), data.data(), len) == 0);
  }
}

static void badChecksum(){
  Bytes data = makeData(100);
  CHECK(upload(data, 50, 0x12345678) < 0);
  CHECK(lastError == "Invalid SysEx checksum");
  CHECK(!loader.isReady());
}

static void tooBig(){
  CHECK(send(0, encodeInt(BUFFER_SIZE)) < 0); // the resource header needs room too
  CHECK(lastError == "SysEx too big");
  CHECK(send(0, encodeInt(BUFFER_SIZE - sizeof(ResourceHeader))) == 0);
}

// #104: packages shorter than their index
static void shortPackages(){
  CHECK(sendRaw({0x7d, 0x52, 0x10}) < 0);
  CHECK(sendRaw({0x7d, 0x52, 0x10, 0x00, 0x00}) < 0);
  CHECK(send(0, encodeInt(100)) == 0);
  CHECK(sendRaw({0x7d, 0x52, 0x10, 0x00, 0x00, 0x00, 0x00, 0x01}) < 0); // index 1, no payload
  CHECK(lastError == "Invalid SysEx package");
}

// #106: a package decoding to more than the declared size
static void oversizedPackage(){
  std::fill(patchram.begin(), patchram.end(), 0);
  CHECK(send(0, encodeInt(10)) == 0);
  CHECK(send(1, encode(makeData(203))) < 0);
  CHECK(lastError == "SysEx package too big");
  // the bytes after the declared size are untouched
  CHECK(patchram[sizeof(ResourceHeader) + 10] == 0);
}

// #105: a checksum package with an index but a short checksum
static void shortChecksum(){
  Bytes data = makeData(14);
  CHECK(send(0, encodeInt(data.size())) == 0);
  CHECK(send(1, encode(data)) == 0);
  CHECK(send(2, {0x01, 0x02}) < 0);
  CHECK(lastError == "Missing checksum");
}

// #107: a patch shorter than its header
static void shortPatch(){
  Bytes data = makeData(8);
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  CHECK(!loader.setPatchSlot(1));
  CHECK(lastError == "Patch too small");
}

// #108: a SAVE name that ends with the message
static void saveName(){
  Bytes data = makeData(20);
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  char* name = new char[4];
  memcpy(name, "Abcd", 4); // no NUL
  CHECK(loader.setResourceName(name, 4));
  CHECK(std::string(storage.name) == "Abcd");
  delete[] name;
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  CHECK(!loader.setResourceName("", 1));
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  CHECK(!loader.setResourceName("0123456789abcdef", 16)); // no room for the NUL
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  CHECK(loader.setResourceName("0123456789abcde", 16));
}

// Slot MAX_NUMBER_OF_PATCHES (40) numbers the first resource in SEND and
// FLASH_ERASE, so a patch can't be stored there
static void patchSlots(){
  Bytes data = makeData(sizeof(ProgramHeader) + 16);
  const uint32_t magic = 0xDADAC0DE;
  memcpy(data.data(), &magic, sizeof(magic));
  uint32_t crc = crc32(data.data(), data.size(), 0);
  CHECK(upload(data, 203, crc) > 0);
  CHECK(!loader.setPatchSlot(MAX_NUMBER_OF_PATCHES));
  CHECK(lastError == "Invalid STORE slot");
  CHECK(upload(data, 203, crc) > 0);
  CHECK(!loader.setPatchSlot(MAX_NUMBER_OF_PATCHES + 1));
  CHECK(lastError == "Invalid STORE slot");
  CHECK(upload(data, 203, crc) > 0);
  lastError.clear();
  CHECK(loader.setPatchSlot(MAX_NUMBER_OF_PATCHES - 1));
  CHECK(lastError.empty());
  CHECK((((ResourceHeader*)patchram.data())->flags & 0xff) == MAX_NUMBER_OF_PATCHES - 1);
}

static void outOfSequence(){
  CHECK(send(0, encodeInt(100)) == 0);
  CHECK(send(2, encode(makeData(10))) < 0);
  CHECK(lastError == "SysEx package out of sequence");
}

// #146: an upload dropped mid transfer (e.g. by a program change) writes nothing more
static void cancelledUpload(){
  loader.clear();
  CHECK(!loader.isLoading());
  CHECK(send(0, encodeInt(100)) == 0);
  CHECK(loader.isLoading());
  CHECK(send(1, encode(makeData(10))) == 0);
  loader.setError("Upload cancelled by program change");
  CHECK(!loader.isLoading());
  std::fill(patchram.begin(), patchram.end(), 0);
  CHECK(send(2, encode(makeData(10))) < 0);
  CHECK(lastError == "SysEx package out of sequence");
  CHECK(std::all_of(patchram.begin(), patchram.end(), [](uint8_t b){ return b == 0; }));
  CHECK(!loader.isLoading());
  Bytes data = makeData(20);
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  CHECK(loader.isLoading()); // a complete upload still holds the buffer
}

// #147: a new upload doesn't take the buffer while the flash task stores from it
static void busyStoring(){
  Bytes data = makeData(20);
  CHECK(upload(data, 203, crc32(data.data(), data.size(), 0)) > 0);
  Bytes stored(patchram.begin(), patchram.begin() + sizeof(ResourceHeader) + data.size());
  loader.clear(); // as STORE does after saveToFlash
  program.flashWritePending = true;
  CHECK(send(0, encodeInt(100)) < 0);
  CHECK(lastError == "Busy storing previous upload");
  CHECK(!loader.isLoading());
  CHECK(std::equal(stored.begin(), stored.end(), patchram.begin())); // buffer untouched
  program.flashWritePending = false;
  CHECK(send(0, encodeInt(100)) == 0);
}

int main(){
  validUpload();
  badChecksum();
  tooBig();
  shortPackages();
  oversizedPackage();
  shortChecksum();
  shortPatch();
  saveName();
  patchSlots();
  outOfSequence();
  cancelledUpload();
  busyStoring();
  printf("FirmwareLoaderTest: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}

