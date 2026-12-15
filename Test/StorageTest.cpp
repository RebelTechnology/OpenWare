/* Host unit test for Source/Storage.cpp on SPI NOR flash, simulated in RAM,
 * with the board stand-in in stubs-nor/: make -C Test */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <random>
#include <unistd.h>
#include "Storage.h"
#include "ResourceHeader.h"
#include "crc32.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

// simulated NOR flash: programming only clears bits, erase sets them
static std::vector<uint8_t> nor(EXTERNAL_STORAGE_SIZE, 0xff);
static bool nor_write_fails = false, nor_erase_fails = false; // a flash that stops answering
extern "C" {
  int flash_init(void*){ return 0; }
  int flash_read(uint32_t address, uint8_t* data, size_t length){
    if(address + length > nor.size()) return -1;
    memcpy(data, &nor[address], length);
    return 0;
  }
  int flash_write(uint32_t address, const uint8_t* data, size_t length){
    if(address + length > nor.size() || nor_write_fails) return -1;
    for(size_t i = 0; i < length; ++i)
      nor[address+i] &= data[i];
    return 0;
  }
  int flash_erase(uint32_t address, size_t size){
    if(address + size > nor.size() || nor_erase_fails) return -1;
    memset(&nor[address], 0xff, size);
    return 0;
  }
  void device_watchdog_tickle(){}
}

// defrag staging RAM; resources are uploaded into its start, as the loader does
static const size_t EXTRAM_SIZE = 9*1024*1024; // room to stage more than the storage holds
static std::vector<char> extram(EXTRAM_SIZE);
char* test_extram = extram.data();
char* test_extram_size = (char*)EXTRAM_SIZE;
char* test_patchram = NULL;
char* test_patchram_size = NULL;
SPI_HandleTypeDef hspi1;
#ifdef NO_INTERNAL_FLASH
char _FLASH_STORAGE_BEGIN, _FLASH_STORAGE_END; // no internal flash storage
#else
// internal flash storage, all erased: these tests store NOR resources only,
// so the eeprom functions (which take 32-bit addresses) are never called
static std::vector<char> internal(16*1024, (char)0xff);
char* test_flash_begin = internal.data();
char* test_flash_end = internal.data() + internal.size();
extern "C" {
  void eeprom_lock(){}
  void eeprom_unlock(){}
  int eeprom_wait(){ return 0; }
  int eeprom_write_block(uint32_t, void*, uint32_t){ abort(); }
  int eeprom_write_word(uint32_t, uint32_t){ abort(); }
  int eeprom_erase(uint32_t, uint32_t){ abort(); }
}
#endif

static std::vector<std::string> errors;
extern "C" void error(int8_t, const char* reason){ errors.push_back(reason); }
extern "C" {
  void setProgress(uint16_t, const char*){}
  void debugMessage(const char*){}
}

static std::vector<uint8_t> makeData(size_t len, uint32_t seed){
  std::mt19937 rng(seed);
  std::vector<uint8_t> d(len);
  for(auto& b : d) b = rng();
  return d;
}

// write a resource the way the loader does: header space, then data, in extram
static size_t store(const char* name, const std::vector<uint8_t>& data, uint32_t flags = RESOURCE_PORT_MAPPED){
  uint8_t* buf = (uint8_t*)extram.data();
  memcpy(buf + sizeof(ResourceHeader), data.data(), data.size());
  return storage.writeResource(name, buf, data.size(), flags);
}

static bool matches(const char* name, const std::vector<uint8_t>& data){
  Resource* r = storage.getResourceByName(name);
  if(!r || r->getDataSize() != data.size())
    return false;
  std::vector<uint8_t> out(data.size());
  storage.readResource(r->getHeader(), out.data(), 0, out.size());
  return out == data && storage.getChecksum(r) == crc32(data.data(), data.size(), 0);
}

static void reset(){
  nor_write_fails = nor_erase_fails = false;
  std::fill(nor.begin(), nor.end(), 0xff);
  errors.clear();
  storage.init();
}

static bool reported(const char* reason){
  for(auto& e : errors)
    if(e == reason)
      return true;
  return false;
}

static size_t countValid(){
  size_t n = 0;
  for(size_t i = 0; i < storage.getNumberOfResources(); ++i)
    n += storage.getResource(i)->isValid();
  return n;
}

// #103: a write reports no error, and the data reads back
static void writeAndRead(){
  reset();
  auto a = makeData(1000, 1), b = makeData(70000, 2);
  CHECK(store("a.bin", a) > 0);
  CHECK(store("b.bin", b) > 0);
  CHECK(errors.empty());
  CHECK(matches("a.bin", a));
  CHECK(matches("b.bin", b));
  storage.init(); // from flash again
  CHECK(matches("a.bin", a));
  CHECK(matches("b.bin", b));
}

// #102: the name field is zero after the name
static void namePadding(){
  reset();
  memset(extram.data(), 0x5a, sizeof(ResourceHeader)); // stale bytes where the header goes
  CHECK(store("ab", makeData(10, 3)) > 0);
  ResourceHeader header;
  memcpy(&header, &nor[0], sizeof(header));
  CHECK(strcmp(header.name, "ab") == 0);
  for(size_t i = 3; i < sizeof(header.name); ++i)
    CHECK(header.name[i] == 0);
}

// #99: the NOR index holds MAX_SPI_FLASH_HEADERS-1 resources and its free entry,
// also on boards with internal flash storage, whose entries come first
static void indexFull(){
  reset();
  size_t n = 0;
  char name[16];
  for(; n < MAX_RESOURCE_HEADERS + 5; ++n){
    snprintf(name, sizeof(name), "r%zu", n);
    if(store(name, makeData(100, n)) == 0)
      break;
  }
  CHECK(n == MAX_SPI_FLASH_HEADERS - 1);
  CHECK(reported("Too many resources"));
  CHECK(storage.getNumberOfResources() <= MAX_RESOURCE_HEADERS);
  CHECK(matches("r0", makeData(100, 0)));
  // erasing one makes room for another, without an explicit index()
  CHECK(storage.eraseResource("r3"));
  errors.clear();
  CHECK(store("again", makeData(100, 1000)) > 0);
  CHECK(errors.empty());
  CHECK(matches("again", makeData(100, 1000)));
  CHECK(storage.getResourceByName("r3") == NULL);
  // more resources in flash than the index holds: index them without overrunning it
  uint32_t address = 0;
  for(size_t i = 0; i < 60; ++i){
    ResourceHeader h;
    storage.writeResourceHeader(&h, "x", 10, 0, RESOURCE_PORT_MAPPED);
    flash_write(address, (uint8_t*)&h, sizeof(h));
    address += 256;
  }
  errors.clear();
  storage.index();
  CHECK(storage.getNumberOfResources() <= MAX_RESOURCE_HEADERS);
  CHECK(reported("Too many resources"));
}

static void writeCorruptHeader(uint32_t address, uint32_t magic, uint32_t size, uint32_t flags){
  ResourceHeader h;
  memset(&h, 0, sizeof(h));
  h.magic = magic;
  h.size = size;
  h.flags = flags;
  flash_write(address, (uint8_t*)&h, sizeof(h));
}

// #100, #101: corrupt headers end the scan or are skipped, never loop or crash
static void corruptHeaders(){
  const uint32_t magics[] = {RESOURCE_VALID_MAGIC, RESOURCE_ERASED_MAGIC, 0x12345678};
  const uint32_t sizes[] = {0xffffffe0, 0xffffff00, 0x7fffffff, EXTERNAL_STORAGE_SIZE, 0};
  for(uint32_t magic : magics){
    for(uint32_t size : sizes){
      reset();
      auto a = makeData(500, 4), b = makeData(600, 5);
      CHECK(store("a.bin", a) > 0);
      uint32_t corrupt = storage.getResourceByName("a.bin")->getTotalSize(); // right after a.bin
      writeCorruptHeader(corrupt, magic, size, RESOURCE_PORT_MAPPED);
      // a resource behind the corrupt header
      uint8_t* buf = (uint8_t*)extram.data();
      storage.writeResourceHeader(buf, "b.bin", b.size(), crc32(b.data(), b.size(), 0), RESOURCE_PORT_MAPPED);
      memcpy(buf + sizeof(ResourceHeader), b.data(), b.size());
      flash_write(corrupt + 256, buf, sizeof(ResourceHeader) + b.size());
      errors.clear();
      storage.index();
      CHECK(matches("a.bin", a));
      if(size != 0 && magic != 0x12345678 && size < EXTERNAL_STORAGE_SIZE)
	continue; // a plausible size skips over b.bin; nothing more to check
      CHECK(matches("b.bin", b));
      // a new resource goes after everything, and the data mismatch check passes
      auto c = makeData(300, 6);
      errors.clear();
      CHECK(store("c.bin", c) > 0);
      CHECK(matches("c.bin", c));
      CHECK(matches("b.bin", b));
    }
  }
  // no free header anywhere: no free entry, and nothing to write to
  reset();
  writeCorruptHeader(0, 0x12345678, 0, RESOURCE_PORT_MAPPED);
  for(uint32_t address = 256; address < EXTERNAL_STORAGE_SIZE; address += 256)
    nor[address] = 0;
  storage.index();
  CHECK(storage.getFreeSize(RESOURCE_PORT_MAPPED) == 0);
  // without RAM to defrag in, the write is refused
  static uint8_t outside[sizeof(ResourceHeader) + 10];
  CHECK(storage.writeResource("d.bin", outside, 10, RESOURCE_PORT_MAPPED) == 0);
  CHECK(reported("Not enough storage"));
  // a defrag keeps the valid resources only, so it clears the corruption
  auto d = makeData(10, 7);
  CHECK(store("d.bin", d) > 0);
  CHECK(matches("d.bin", d));
}

// random headers: the index always terminates within its bounds
static void fuzzIndex(){
  std::mt19937 rng(42);
  for(int round = 0; round < 200; ++round){
    std::fill(nor.begin(), nor.begin() + 64*1024, 0xff);
    std::fill(nor.begin() + 64*1024, nor.end(), 0xff);
    for(uint32_t address = 0; address < 64*1024; address += 256){
      if(rng() % 3 == 0) continue;
      uint32_t pick = rng() % 4;
      uint32_t magic = pick == 0 ? RESOURCE_VALID_MAGIC : pick == 1 ? RESOURCE_ERASED_MAGIC : rng();
      uint32_t size = rng() % 2 ? rng() % 2000 : rng();
      writeCorruptHeader(address, magic, size, rng());
    }
    storage.index();
    CHECK(storage.getNumberOfResources() <= MAX_RESOURCE_HEADERS);
    for(size_t i = 0; i < storage.getNumberOfResources(); ++i)
      if(storage.getResource(i)->isValid())
	storage.getResource(i)->getName();
  }
}

// #98: defrag keeps every valid resource, headers included
static void defrag(){
  reset();
  auto a = makeData(1000, 8), b = makeData(300000, 9), c = makeData(5000, 10);
  CHECK(store("a.bin", a) > 0);
  CHECK(store("b.bin", b) > 0);
  CHECK(store("c.bin", c) > 0);
  CHECK(storage.eraseResource("b.bin"));
  storage.index();
  std::vector<char> buffer(storage.getUsedSize(RESOURCE_PORT_MAPPED));
  CHECK(storage.defrag(buffer.data(), buffer.size(), RESOURCE_PORT_MAPPED));
  CHECK(matches("a.bin", a));
  CHECK(matches("c.bin", c));
  CHECK(storage.getResourceByName("b.bin") == NULL);
  CHECK(countValid() == 2);
  // c.bin follows a.bin directly now
  CHECK(storage.getResourceByName("c.bin")->getAddress() == storage.getResourceByName("a.bin")->getTotalSize());
  // too small a buffer: refused, storage unchanged
  std::vector<uint8_t> before(nor.begin(), nor.begin() + 64*1024);
  CHECK(!storage.defrag(buffer.data(), 100, RESOURCE_PORT_MAPPED));
  CHECK(std::vector<uint8_t>(nor.begin(), nor.begin() + 64*1024) == before);
}

// a write that needs a defrag, staged in the RAM after the upload
static void writeWithDefrag(){
  reset();
  auto small = makeData(2000, 11);
  CHECK(store("small.bin", small) > 0);
  // overwrite one resource until storage is full of erased copies
  size_t big = 1500*1024;
  for(uint32_t k = 0; k < 6; ++k)
    CHECK(store("big.bin", makeData(big, 100 + k)) > 0);
  CHECK(errors.empty());
  CHECK(matches("small.bin", small));
  CHECK(matches("big.bin", makeData(big, 105)));
  CHECK(countValid() == 2);
  // too big to fit even after a defrag: refused before the old copy is erased
  CHECK(store("big.bin", makeData(EXTERNAL_STORAGE_SIZE - 1000, 200)) == 0);
  CHECK(reported("Not enough storage"));
  CHECK(matches("big.bin", makeData(big, 105)));
}

// #151: an in-memory flag in flash is corrupt, its size can't wrap the walk
static void inMemoryHeaders(){
  // an erased header steps to an in-memory one whose size wraps back to 0
  reset();
  writeCorruptHeader(0, RESOURCE_ERASED_MAGIC, 0, RESOURCE_PORT_MAPPED);
  writeCorruptHeader(0x100, RESOURCE_ERASED_MAGIC, 0xfffffee0, RESOURCE_IN_MEMORY|RESOURCE_PORT_MAPPED);
  errors.clear();
  storage.index(); // used to loop forever
  CHECK(reported("Invalid resource"));
  CHECK(storage.getNumberOfResources() <= MAX_RESOURCE_HEADERS);
  // the same with a valid resource at 0: indexed once, not until the index is full
  reset();
  auto a = makeData(10, 12);
  CHECK(store("a.bin", a) > 0);
  writeCorruptHeader(0x100, RESOURCE_ERASED_MAGIC, 0xfffffee0, RESOURCE_IN_MEMORY|RESOURCE_PORT_MAPPED);
  errors.clear();
  storage.index();
  CHECK(!reported("Too many resources"));
  CHECK(countValid() == 1);
  CHECK(matches("a.bin", a));
  // an erased header with all flags set and a size that steps past the end
  reset();
  const uint8_t bytes[] = {0x00, 0x00, 0xda, 0xda, 0xb7};
  flash_write(0, bytes, sizeof(bytes));
  storage.index();
  // the corrupt header is skipped: free space starts at the next page
  CHECK(storage.getFreeSize(RESOURCE_PORT_MAPPED) == EXTERNAL_STORAGE_SIZE - 0x100);
  auto b = makeData(3, 13);
  CHECK(store("b", b) > 0);
  CHECK(matches("b", b));
  storage.index(); // from flash again
  CHECK(matches("b", b));
  CHECK(nor[0] == 0x00 && nor[4] == 0xb7); // header at 0 not overwritten
}

// #152: without internal flash a memory-mapped flag is ignored, and a defrag
// writes back to the NOR flash it erased
#ifdef NO_INTERNAL_FLASH
static void memoryMappedWithoutInternalFlash(){
  reset();
  auto patch = makeData(100, 14);
  CHECK(store("patch", patch, RESOURCE_PORT_MAPPED|RESOURCE_USER_PATCH|1) > 0);
  // an erased resource fills the rest but 512 bytes
  writeCorruptHeader(0x100, RESOURCE_ERASED_MAGIC, EXTERNAL_STORAGE_SIZE - 0x100 - 512 - sizeof(ResourceHeader), RESOURCE_PORT_MAPPED);
  storage.index();
  CHECK(storage.getFreeSize(RESOURCE_PORT_MAPPED) == 512);
  auto c = makeData(1000, 15);
  errors.clear();
  CHECK(store("c.bin", c, RESOURCE_PORT_MAPPED|RESOURCE_MEMORY_MAPPED|2) > 0);
  CHECK(errors.empty());
  CHECK(matches("patch", patch));
  CHECK(matches("c.bin", c));
  storage.init(); // from flash again
  CHECK(matches("patch", patch));
  CHECK(matches("c.bin", c));
  // a defrag with both flags writes back to the NOR flash
  CHECK(storage.eraseResource("c.bin"));
  std::vector<char> buffer(storage.getUsedSize(RESOURCE_PORT_MAPPED|RESOURCE_MEMORY_MAPPED));
  CHECK(storage.defrag(buffer.data(), buffer.size(), RESOURCE_PORT_MAPPED|RESOURCE_MEMORY_MAPPED));
  CHECK(matches("patch", patch));
  CHECK(countValid() == 1);
}
#endif

// #167: a stored name without a NUL in its field, and names of 16 or more characters
static void unterminatedName(){
  reset();
  auto a = makeData(10, 19), b = makeData(10, 20);
  CHECK(store("a.bin", a) > 0);
  ResourceHeader h;
  storage.writeResourceHeader(&h, "x", 10, 0x12345600, RESOURCE_PORT_MAPPED);
  memcpy(h.name, "abcdefghijklmnop", sizeof(h.name)); // no NUL; the checksum's first byte is 0
  flash_write(0x100, (uint8_t*)&h, sizeof(h));
  storage.index();
  CHECK(countValid() == 2);
  CHECK(storage.getResourceByName("abcdefghijklmnop") == NULL);
  CHECK(storage.getResourceByName("abcdefghijklmnopq") == NULL);
  CHECK(storage.getResourceByName("abcdefghijklmno") == NULL);
  CHECK(matches("a.bin", a));
  CHECK(store("abcdefghijklmno", b) > 0); // 15 characters, the longest name stored
  CHECK(matches("abcdefghijklmno", b));
}

// #168: a flash write or erase that fails (a poll timed out) is reported, and a
// defrag doesn't write back over flash it couldn't erase
static void flashFailures(){
  reset();
  auto a = makeData(1000, 16), b = makeData(70000, 17);
  CHECK(store("a.bin", a) > 0);
  nor_write_fails = true;
  store("b.bin", b);
  CHECK(reported("Write failed"));
  nor_write_fails = false;
  CHECK(matches("a.bin", a));
  CHECK(storage.getResourceByName("b.bin") == NULL);
  // erase
  errors.clear();
  nor_erase_fails = true;
  CHECK(!storage.erase(RESOURCE_PORT_MAPPED));
  CHECK(reported("Erase failed"));
  CHECK(matches("a.bin", a));
  // defrag: the erase fails, nothing is written back
  CHECK(store("c.bin", makeData(500, 18)) > 0);
  CHECK(storage.eraseResource("c.bin"));
  std::vector<uint8_t> before(nor.begin(), nor.begin() + 64*1024);
  std::vector<char> buffer(storage.getUsedSize(RESOURCE_PORT_MAPPED));
  errors.clear();
  CHECK(!storage.defrag(buffer.data(), buffer.size(), RESOURCE_PORT_MAPPED));
  CHECK(reported("Erase failed"));
  CHECK(std::vector<uint8_t>(nor.begin(), nor.begin() + 64*1024) == before);
  nor_erase_fails = false;
  CHECK(storage.erase(RESOURCE_PORT_MAPPED));
  CHECK(countValid() == 0);
}

int main(){
  alarm(60); // a test that loops forever fails
  writeAndRead();
  namePadding();
  indexFull();
  corruptHeaders();
  fuzzIndex();
  defrag();
  writeWithDefrag();
  inMemoryHeaders();
#ifdef NO_INTERNAL_FLASH
  memoryMappedWithoutInternalFlash();
#endif
  flashFailures();
  unterminatedName();
  printf("%s: %s (%d failures)\n",
#ifdef NO_INTERNAL_FLASH
         "StorageTest",
#else
         "StorageInternalTest",
#endif
         failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
