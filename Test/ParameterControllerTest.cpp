/* Host unit test for Source/ParameterController.hpp: make -C Test (builds with -fsanitize=address,undefined) */
#include <cstdint>
#include <cstdio>
#include <cstring>
#define NOF_PARAMETERS 40 /* as on Lich and Genius */
class ScreenBuffer;
#include "ParameterController.hpp"

static int failures = 0;
#define CHECK(cond) do { if(!(cond)){ printf("%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

void error(int8_t, const char*){}
void setErrorStatus(int8_t){}

class TestController : public ParameterController {
public:
  void draw(ScreenBuffer&){}
  void updateEncoders(int16_t*, uint8_t){}
};

static void outputs_every_parameter(){
  // #149: each parameter, 31 to 39 included, is an output on its own
  for(uint8_t pid = 0; pid < NOF_PARAMETERS; ++pid){
    TestController p;
    p.reset();
    p.setName(pid, "Out>");
    for(uint8_t i = 0; i < NOF_PARAMETERS; ++i){
      CHECK(p.isOutput(i) == (i == pid));
      CHECK(p.isInput(i) == (i != pid));
    }
    p.setName(pid, "In");
    for(uint8_t i = 0; i < NOF_PARAMETERS; ++i)
      CHECK(p.isInput(i));
  }
}

static void clearing_one_keeps_the_others(){
  // #149: clearing parameter 31 left bits 32 to 63 cleared too
  TestController p;
  p.reset();
  for(uint8_t pid = 0; pid < NOF_PARAMETERS; ++pid)
    p.setName(pid, "Out>");
  p.setName(31, "In");
  for(uint8_t i = 0; i < NOF_PARAMETERS; ++i)
    CHECK(p.isOutput(i) == (i != 31));
  CHECK(!p.isOutput(NOF_PARAMETERS));
}

static void empty_name(){
  // #150: an empty name read the byte before it
  char buf[2] = {'>', '\0'};
  TestController p;
  p.reset();
  p.setName(3, buf + 1); // "", right after a '>'
  CHECK(p.isInput(3));
  CHECK(strcmp(p.getName(3), "") == 0);
}

int main(){
  outputs_every_parameter();
  clearing_one_keeps_the_others();
  empty_name();
  if(failures){
    printf("ParameterControllerTest: %d failures\n", failures);
    return 1;
  }
  printf("ParameterControllerTest: all passed\n");
  return 0;
}
