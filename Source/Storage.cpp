#include <cstring>
#include <algorithm>
#include "device.h"
#include "message.h"
#include "Storage.h"
#include "eepromcontrol.h"
#include "callbacks.h"
#include "crc32.h"
#ifndef USE_BOOTLOADER_MODE
#include "cmsis_os.h"
#endif

#ifdef USE_NOR_FLASH
#include "flash.h"

struct NorHeader : ResourceHeader {
  uint32_t address;
};

static NorHeader nor_index[MAX_SPI_FLASH_HEADERS];
#endif

Storage storage;

#ifdef USE_FLASH
/*
 * First align-sized block from which memory-mapped flash is blank up to end,
 * or NULL if there is no room for a header there.
 */
static void* findBlankTail(void* begin, void* end, size_t align){
  uint32_t* p = (uint32_t*)end;
  while(p > (uint32_t*)begin && p[-1] == RESOURCE_FREE_MAGIC)
    p--;
  uintptr_t a = ((uintptr_t)p + align-1) & ~(uintptr_t)(align-1);
  if(a + sizeof(ResourceHeader) > (uintptr_t)end)
    return NULL;
  return (void*)a;
}
#endif

#ifdef USE_NOR_FLASH
uint32_t findFirstFreePage(uint32_t start, uint32_t end, size_t align){
  uint32_t quad[4]; // read 16 bytes at a time (slow but memory efficient)
  uint32_t address = end-align; // start at the end
  uint16_t progress = 0;
  while(address > start){
    setProgress(progress, "Index");
    flash_read(address, (uint8_t*)quad, sizeof(quad));
    if(RESOURCE_FREE_MAGIC != (quad[0] & quad[1] & quad[2] & quad[3]))
      break;
    address -= sizeof(quad);
    progress = (end-address)*4095LL/(end-start);
    device_watchdog_tickle();
  }
  if(address > start)
    return (address+sizeof(quad) + (align-1)) & ~(align-1) ;
  return end;
}
#endif
  
void Storage::init(){
#if defined USE_SPI_FLASH
  extern SPI_HandleTypeDef SPI_FLASH_HANDLE;
  if(flash_init(&SPI_FLASH_HANDLE))
    error(FLASH_ERROR, "Init failed");     
#elif defined USE_QSPI_FLASH
  extern QSPI_HandleTypeDef QSPI_FLASH_HANDLE;
  if(flash_init(&QSPI_FLASH_HANDLE))
    error(FLASH_ERROR, "Init failed");     
#endif
  index();
}

/*
 * Index layout: the valid internal flash resources followed by one entry for
 * the free space after them, then the same for NOR flash. Each part ends with
 * its free entry, so it holds at most its share of entries minus one valid
 * resources. A resource that doesn't fit stays in flash but isn't indexed.
 */
void Storage::index(){
  memset(resources, 0, sizeof(resources));
  size_t i = 0;
  size_t progress = 0;
  bool corrupt = false;
  (void)corrupt;
#ifdef USE_FLASH
  {
    const size_t last = MAX_RESOURCE_HEADERS - MAX_SPI_FLASH_HEADERS - 1;
    void* end = (void*)INTERNAL_STORAGE_END;
    resources[i].setHeader((ResourceHeader*)(INTERNAL_STORAGE_BEGIN));
    while(i < last){
      Resource* resource = &resources[i];
      ResourceHeader* header = resource->getHeader();
      if(resource->isUsed() && !resource->isInMemory()){
	// isUsed() checks the size, so each step moves forward and stays in storage;
	// it doesn't bound in-memory sizes, and stored headers are never in memory
	ResourceHeader* next = resource->getNextHeader();
	if(resource->isValid())
	  i++;
	resources[i].setHeader(next);
	setProgress(progress += 4095/MAX_RESOURCE_HEADERS, "Indexing");
      }else if(resource->isFree() && findBlankTail(header, end, 32) == header){
	break; // free space up to the end
      }else{
	// corrupt header, or a blank gap before more data: skip a block and
	// look for the next header, so resources after it are still found
	if(!corrupt)
	  error(FLASH_ERROR, "Invalid resource");
	corrupt = true;
	ResourceHeader* next = (ResourceHeader*)((uint8_t*)header + 32);
	resource->setHeader((uint8_t*)next + sizeof(ResourceHeader) <= (uint8_t*)end ? next : NULL);
	if(!resource->getHeader())
	  break;
      }
    }
    ResourceHeader* header = resources[i].getHeader();
    if(header && !(resources[i].isFree() && findBlankTail(header, end, 32) == header)){
      // index full: point the free entry to the blank space after all data, or NULL
      error(FLASH_ERROR, "Too many resources");
      resources[i].setHeader((ResourceHeader*)findBlankTail(header, end, 32));
    }
    i++;
  }
#endif
#ifdef USE_NOR_FLASH
  uint32_t address = 0;
  NorHeader* header = &nor_index[0];
  memset(nor_index, 0, sizeof(nor_index));
  header->address = address;
  resources[i].setHeader(header);
  flash_read(address, (uint8_t*)header, sizeof(ResourceHeader));
  while(header < &nor_index[MAX_SPI_FLASH_HEADERS-1] && !resources[i].isFree()){
    if(resources[i].isUsed() && !resources[i].isInMemory()){
      // isUsed() checks the size, so each step moves forward and stays in storage;
      // it doesn't bound in-memory sizes, and stored headers are never in memory
      address += resources[i].getTotalSize();
      if(resources[i].isValid())
	resources[++i].setHeader(++header);
    }else{
      // corrupt header: skip a page and look for the next header
      if(!corrupt)
	error(FLASH_ERROR, "Invalid resource");
      corrupt = true;
      address += 256;
      if(address + sizeof(ResourceHeader) > EXTERNAL_STORAGE_SIZE)
	break;
    }
    header->address = address;
    flash_read(address, (uint8_t*)header, sizeof(ResourceHeader));
    setProgress(progress += 4095/MAX_RESOURCE_HEADERS, "Indexing");
  }
  if(!resources[i].isFree()){
    error(FLASH_ERROR, resources[i].isUsed() ? "Too many resources" : "Invalid resource");
    // set resource to point to first free block, or NULL
    address = findFirstFreePage(resources[i].getAddress(), EXTERNAL_STORAGE_SIZE, 256);
    if(address < EXTERNAL_STORAGE_SIZE){
      header = (NorHeader*)resources[i].getHeader();
      header->address = address;
      flash_read(address, (uint8_t*)header, sizeof(ResourceHeader));
    }else{
      resources[i].setHeader(NULL);
    }
  }
  i++;
#endif
  setProgress(4095, "Indexing");
  resource_count = i; // including the free entries
}

uint32_t Storage::getChecksum(ResourceHeader* header){
  Resource resource(header);
  return getChecksum(&resource);
}

uint32_t Storage::getChecksum(Resource* resource){
  uint32_t crc = 0;
  if(resource->isMemoryMapped()){
    crc = crc32(resource->getData(), resource->getDataSize(), 0);
#ifdef USE_NOR_FLASH
  }else{
    uint8_t data[32]; // read chunk of bytes at a time
    uint32_t address = resource->getAddress() + sizeof(ResourceHeader);
    uint32_t end = address + resource->getDataSize();
    while(address < end){
      size_t len = std::min(sizeof(data), (size_t)(end-address));
      flash_read(address, data, len);
      crc = crc32(data, len, crc);
      address += len;
    }
#endif
  }
  return crc;
}

size_t Storage::readResource(ResourceHeader* header, void* data, size_t offset, size_t length){
  Resource resource(header);
  size_t ret = 0;
  if(header){
    size_t len = std::min(resource.getDataSize()-offset, length);
    if(resource.isInMemory()){
      memmove(data, resource.getData()+offset, len);
      ret = len;
    }else if(resource.isMemoryMapped()){
      memcpy(data, resource.getData()+offset, len);
      ret = len;
    }else{
#ifdef USE_NOR_FLASH
      uint32_t address = resource.getAddress();
      memset(data, 0, len);
      flash_read(address+sizeof(ResourceHeader)+offset, (uint8_t*)data, len);
      ret = len;
#endif
    }
  }
  return ret;    
}

bool Storage::eraseResource(uint8_t slot){
  Resource* resource = getResourceBySlot(slot);
  if(resource)
    return eraseResource(resource);
  return false;
}

bool Storage::eraseResource(const char* name){
  Resource* resource = getResourceByName(name);
  if(resource)
    return eraseResource(resource);
  return false;
}

bool Storage::eraseResource(ResourceHeader* header){
  Resource resource(header);
  return eraseResource(&resource);
}

// mark as deleted; true on success
bool Storage::eraseResource(Resource* resource){
  bool status = false;  
  if(resource->isMemoryMapped()){
#ifdef USE_FLASH
    ResourceHeader* header = resource->getHeader();
    eeprom_unlock();
    eeprom_wait(); // clear flash flags
#ifdef STM32H743xx
    ResourceHeader copy = *header;
    copy.magic = RESOURCE_ERASED_MAGIC;
    status = eeprom_write_block((uint32_t)(uintptr_t)header, &copy, sizeof(ResourceHeader)) == 0;
#else
    status = eeprom_write_word((uint32_t)(uintptr_t)header, RESOURCE_ERASED_MAGIC) == 0;
#endif
    eeprom_lock();
#endif
  }else{
#ifdef USE_NOR_FLASH
    uint32_t address = resource->getAddress();
    resource->getHeader()->magic = RESOURCE_ERASED_MAGIC;
    status = flash_write(address, (uint8_t*)resource->getHeader(), 4) == 0; // write new magic
#endif
  }
  // rebuild the index so its entry can be reused; resource is stale after this
  index();
  return status;
}

/**
 * Get patch or resource with the given name. A stored name need not end in a
 * NUL within its field, so compare at most the field; a name as long as the
 * field or longer matches nothing.
 */
Resource* Storage::getResourceByName(const char* name){
  const size_t len = sizeof(ResourceHeader::name);
  if(strnlen(name, len) == len)
    return NULL;
  for(size_t i=0; i<resource_count; ++i){
    if(resources[i].isValid()
       && strncmp(name, resources[i].getName(), len) == 0)
      return &resources[i];
  }
  return NULL;
}

/**
 * Get patch or resource with the given slot number
 */
Resource* Storage::getResourceBySlot(uint8_t slot){
  for(size_t i=0; i<resource_count; ++i){
    if(resources[i].isValid() &&
       (resources[i].getFlags() & 0xff) == slot)
      return &resources[i];
  }
  return NULL;
}

/**
 * Returns first free resource in either memory-mapped or port-mapped storage,
 * depending on @param flags.
 * @return NULL if no free resource found.
 */
Resource* Storage::getFreeResource(uint32_t flags){
  bool mapped = flags & RESOURCE_MEMORY_MAPPED;
  for(size_t i=0; i<MAX_RESOURCE_HEADERS; ++i)
    if(resources[i].isFree() && resources[i].isMemoryMapped() == mapped)
      return &resources[i];
  return NULL;
}

// erase entire FLASH memory; returns false, after reporting it, if a NOR flash erase failed
bool Storage::erase(uint32_t flags){
  bool status = true;
#ifdef USE_FLASH
  // tbd: keep system resources
  if(flags & RESOURCE_MEMORY_MAPPED){
    eeprom_unlock();
    eeprom_erase(INTERNAL_STORAGE_BEGIN, INTERNAL_STORAGE_SIZE);
    eeprom_lock();
  }
#endif
#ifdef USE_NOR_FLASH
  if(flags & RESOURCE_PORT_MAPPED){
    constexpr size_t blocksize = 64*1024;
    uint32_t endaddress = findFirstFreePage(0, EXTERNAL_STORAGE_SIZE, blocksize);
    for(uint32_t address=0; address < endaddress; address += blocksize){
      setProgress(address*4095LL/endaddress, "Erasing");
      if(flash_erase(address, blocksize) < 0){ // 450 to 1150 mS each
	error(FLASH_ERROR, "Erase failed");
	status = false;
	break;
      }
      device_watchdog_tickle();
#ifndef USE_BOOTLOADER_MODE
      vTaskDelay(2);
#endif
    }
    setProgress(4095, "Erasing");
  }
#endif
  index();
  return status;
}

/*
 * Rewrite the valid resources with the given flags without the erased ones in
 * between, staging them in buffer. Returns false, without changing storage, if
 * buffer can't hold them all, and false if the erase failed (reported).
 */
bool Storage::defrag(void* buffer, size_t size, uint32_t flags){
  uint8_t* ptr = (uint8_t*)buffer;
  if(getUsedSize(flags) > size){
    error(FLASH_ERROR, "Not enough RAM to defrag");
    return false;
  }
  size_t offset = 0;
  for(size_t i=0; i<resource_count; ++i){
    Resource* resource = &resources[i];
    if(resource->isValid() && resource->flagsContain(flags)){
      // header and data, padded to the storage alignment like erased flash
      size_t total = resource->getTotalSize();
      memcpy(ptr+offset, resource->getHeader(), sizeof(ResourceHeader));
      size_t len = sizeof(ResourceHeader) +
	readResource(resource->getHeader(), ptr+offset+sizeof(ResourceHeader), 0, resource->getDataSize());
      memset(ptr+offset+len, 0xff, total-len);
      offset += total;
    }
  }
  if(!erase(flags))
    return false; // don't write back over flash that isn't erased
  // write back to the storage that erase() erased
#ifdef USE_FLASH
  if(flags & RESOURCE_MEMORY_MAPPED){
    eeprom_unlock();
    eeprom_write_block(INTERNAL_STORAGE_BEGIN, buffer, offset);
    eeprom_lock();
  }else
#endif
  {
#ifdef USE_NOR_FLASH
    if(flash_write(0, (uint8_t*)buffer, offset) != 0)
      error(FLASH_ERROR, "Write failed");
#endif
  }
  index();
  return true;
}

/*
 * RAM free to stage a defrag in: the rest of the region holding the resource
 * being written, which starts with it. Returns 0 if data is not in a region
 * known to be free while flash is written.
 */
static size_t getDefragSpace(uint8_t* data, size_t length){
  extern char _EXTRAM __attribute__((weak));
  extern char _EXTRAM_SIZE __attribute__((weak));
  extern char _PATCHRAM __attribute__((weak));
  extern char _PATCHRAM_SIZE __attribute__((weak));
  const struct { uint8_t* begin; size_t size; } regions[] = {
    { (uint8_t*)&_EXTRAM, (size_t)&_EXTRAM_SIZE },
    { (uint8_t*)&_PATCHRAM, (size_t)&_PATCHRAM_SIZE },
  };
  for(auto& r : regions){
    if(r.begin && data >= r.begin && data+length <= r.begin+r.size)
      return r.begin+r.size - (data+length);
  }
  return 0;
}

size_t Storage::writeResourceHeader(void* dest, const char* name, size_t datasize, uint32_t crc, uint32_t flags){
  ResourceHeader header;
  memset(&header, 0, sizeof(header)); // no stack bytes after the name
  header.magic = RESOURCE_VALID_MAGIC;
  header.size = datasize;
  strlcpy(header.name, name, sizeof(header.name));
  header.checksum = crc;
  header.flags = flags;
  memcpy(dest, &header, sizeof(header));
  return sizeof(header);
}

// data must already include space for ResourceHeader
size_t Storage::writeResource(const char* name, uint8_t* data, size_t datasize, uint32_t flags){
  uint32_t crc = crc32(data+sizeof(ResourceHeader), datasize, 0);
  writeResourceHeader(data, name, datasize, crc, flags);  
  return writeResource((ResourceHeader*)data);
}

/**
 * Write new or overwrite existing resource. Steps:
 * 1. if it exists, erase (indexed by slot number, if present, or name)
 * 2. if there is not enough remaining storage space, defrag
 * 3. flash header and data
 * 4. verify written data
 * 5. rebuild index
 */
size_t Storage::writeResource(ResourceHeader* header){
  if(header->flags & RESOURCE_IN_MEMORY){
    header->flags &= ~(RESOURCE_IN_MEMORY);
    header->flags |= FLASH_DEFAULT_FLAGS;
  }
#ifndef USE_NOR_FLASH
  header->flags |= RESOURCE_MEMORY_MAPPED; // save everything mem mapped
#endif
#ifndef USE_FLASH
  header->flags &= ~RESOURCE_MEMORY_MAPPED; // no internal flash storage
#endif
  size_t length = header->size+sizeof(ResourceHeader);
  uint32_t flags = header->flags;
  uint8_t slot = flags & 0xff;
  uint8_t* data = (uint8_t*)header;
  Resource* old = NULL;
  if(slot){ // if there is a slot number
    old = getResourceBySlot(slot);
  }else{
    old = getResourceByName(header->name);
  }      
  if(old){
    if(old->getDataSize() == header->size &&
       header->checksum == old->getChecksum()){
      debugMessage("Resource identical");
      return 0;
    }
  }
  // check that it fits, even after a defrag, before erasing the old copy
  Resource resource(header);
  size_t needed = getUsedSize(flags) - (old ? old->getTotalSize() : 0) + resource.getTotalSize();
  if(needed >= getTotalCapacity(flags)){
    error(FLASH_ERROR, "Not enough storage");
    return 0;
  }
  if(old){
    eraseResource(old); // mark as deleted if it exists but is non-identical
  }
  // the resource must end before the end of storage, so a free header follows it
  if(length >= getFreeSize(flags)){
    size_t space = getDefragSpace(data, length);
    if(space == 0 || !defrag(data + length, space, flags) || length >= getFreeSize(flags)){
      error(FLASH_ERROR, "Not enough storage");
      index();
      return 0;
    }
  }
  Resource* dest = getFreeResource(flags);
  if(!dest){
    error(FLASH_ERROR, "No free resources");
    return 0;
  }
  if(isLastEntry(dest)){
    // no index entry would be left for the free space after it
    error(FLASH_ERROR, "Too many resources");
    return 0;
  }
  int status = -1;
  if(dest->isMemoryMapped()){
#ifdef USE_FLASH
    eeprom_unlock();
    eeprom_wait();
    status = eeprom_write_block((uint32_t)(uintptr_t)dest->getHeader(), data, length);
    eeprom_lock();
#endif
  }else{
#ifdef USE_NOR_FLASH
    uint32_t address = dest->getAddress();
    status = flash_write(address, data, length);
    // the index entry still holds the free header read before the write
    flash_read(address, (uint8_t*)dest->getHeader(), sizeof(ResourceHeader));
#endif
  }
  if(status){
    error(FLASH_ERROR, "Write failed");
  }else if(dest->getTotalSize() < length){ // allow for storage-specific alignment
    error(FLASH_ERROR, "Size mismatch");
  }else if(!verifyData(dest, data, length)){
    error(FLASH_ERROR, "Data mismatch");
  }
  index(); // rebuild index
  return length;
}

bool Storage::isLastEntry(Resource* resource){
  // index() keeps one entry for the free space of each part: the last of
  // resources[] reserved for internal flash, and the last of nor_index[].
  // The NOR entries follow the internal ones in resources[], so tell the
  // parts apart by the header, not by the position in resources[].
#ifdef USE_NOR_FLASH
  uintptr_t header = (uintptr_t)resource->getHeader();
  if(header >= (uintptr_t)nor_index && header < (uintptr_t)(nor_index+MAX_SPI_FLASH_HEADERS))
    return header == (uintptr_t)&nor_index[MAX_SPI_FLASH_HEADERS-1];
#endif
#ifdef USE_FLASH
  if(resource - resources == MAX_RESOURCE_HEADERS - MAX_SPI_FLASH_HEADERS - 1)
    return true;
#endif
  return false;
}

bool Storage::verifyData(Resource* resource, void* data, size_t length){
  if(resource->isMemoryMapped()){
    return memcmp(data, resource->getHeader(), length) == 0;
#ifdef USE_NOR_FLASH
  }else{
    uint32_t quad[4]; // read 16 bytes at a time (slow but memory efficient)
    uint32_t address = resource->getAddress();
    uint8_t* src = (uint8_t*)data;
    while(length){
      size_t len = std::min(length, sizeof(quad));
      flash_read(address, (uint8_t*)quad, len);
      if(memcmp(src, quad, len) != 0)
	return false;
      address += len;
      src += len;
      length -= len;
    }
    return true;
#endif
  }
  return false;
}

size_t Storage::getFreeSize(uint32_t flags){
  size_t total = 0;
#ifdef USE_FLASH
  if(flags & RESOURCE_MEMORY_MAPPED){
    Resource* resource = getFreeResource(RESOURCE_MEMORY_MAPPED);
    if(resource)
      total += INTERNAL_STORAGE_END - (uintptr_t)resource->getHeader();
  }
#endif
#ifdef USE_NOR_FLASH
  if(flags & RESOURCE_PORT_MAPPED){
    Resource* resource = getFreeResource(RESOURCE_PORT_MAPPED);
    if(resource)
      total += EXTERNAL_STORAGE_SIZE - resource->getAddress();
  }
#endif
  return total;
}

size_t Storage::getTotalCapacity(uint32_t flags){
  size_t total = 0;
#ifdef USE_FLASH
  if(flags & RESOURCE_MEMORY_MAPPED)
    total += INTERNAL_STORAGE_SIZE;
#endif
#ifdef USE_NOR_FLASH
  if(flags & RESOURCE_PORT_MAPPED)
    total += EXTERNAL_STORAGE_SIZE;
#endif
  return total;
}
