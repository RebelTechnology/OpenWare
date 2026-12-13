/* Host unit test for Source/ScreenBuffer.cpp: make -C Test (builds with -fsanitize=address,undefined) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "ScreenBuffer.h"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

// message.h functions ScreenBuffer.cpp uses
static char empty[1];
extern "C" char* msg_itoa(int, int){ return empty; }
extern "C" char* msg_ftoa(float, int){ return empty; }

static const int W = 128, H = 64;

static int countLit(ScreenBuffer& s){
  int n = 0;
  for(int y = 0; y < H; ++y)
    for(int x = 0; x < W; ++x)
      n += s.getPixel(x, y) != BLACK;
  return n;
}

static void glyphs(){
  static Colour pixels[W*H];
  ScreenBuffer s(W, H);
  s.setBuffer((uint8_t*)pixels);
  s.fill(BLACK);
  s.drawChar(10, 20, 'A', WHITE, BLACK, 1);
  CHECK(countLit(s) > 0);
  // #157: the font has no glyph for 255; it read past the font array
  for(unsigned c = 0; c < 256; ++c){
    s.fill(BLACK);
    s.drawChar(10, 20, (unsigned char)c, WHITE, BLACK, 1);
    s.drawRotatedChar(40, 20, (unsigned char)c, WHITE, BLACK, 1);
    if(c == 255)
      CHECK(countLit(s) == 0);
  }
}

int main(){
  glyphs();
  if(failures){
    printf("ScreenBufferTest: %d failures\n", failures);
    return 1;
  }
  printf("ScreenBufferTest: all passed\n");
  return 0;
}
