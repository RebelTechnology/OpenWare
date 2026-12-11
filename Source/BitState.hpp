#ifndef __BitState_h__
#define __BitState_h__

class BitState32 {
private:
  uint32_t state;
public:
  BitState32() : state(0) {}
  inline bool get(uint8_t ch){
    return state & (1u<<ch);
  }
  inline void clear(uint8_t ch){
    state &= ~(1u<<ch); // clear engaged flag
  }
  inline void set(uint8_t ch){
    state |= (1u<<ch); // set engaged flag
  }
  inline void set(uint8_t ch, bool value){
    state &= ~((!value)<<ch); // clear engaged flag
    state |= (value<<ch); // set engaged flag
  }
  inline void clear(){
    state = 0x0;
  }
  inline void set(){
    state = 0xffff;
  }
  /* index of the highest set bit, -1 if none */
  inline int getFirstSetIndex(){
    return 31-countLeadingZeros();
  }
  /* leading zero bits: 32 if no bit is set (__builtin_clz(0) is undefined) */
  inline int countLeadingZeros(){
    return state ? __builtin_clz(state) : 32;
  }
  inline uint32_t getState(){
    return state;
  }
};

/* 128 bits boolean state management */
class BitState128 {
private:
  uint32_t state[4];
public:  
  BitState128() {
    clear();
  }
  void clear(){
    memset(state, 0, sizeof(state));
  }
  inline bool isClear(){
    return !(state[0] || state[1] || state[2] || state[3]);
  }
  inline bool isEngaged(uint8_t key){
    if(key < 64){
      if(key < 32)
	return (state[3] & (1u<<key));
      else
	return (state[2] & (1u<<(key-32)));
    }else if(key < 96){
      return (state[1] & (1u<<(key-64)));
    }else
      return (state[0] & (1u<<(key-96)));
  }
  /* index of the highest engaged key, -1 if none */
  inline int getFirstEngagedKeyIndex(){
    return 127-countLeadingZeros();
  }
  inline int countLeadingZeros(){
    if(state[0])
      return __builtin_clz(state[0]);
    if(state[1])
      return __builtin_clz(state[1])+32;
    if(state[2])
      return __builtin_clz(state[2])+64;
    if(state[3])
      return __builtin_clz(state[3])+96;
    return 128; // no key engaged (__builtin_clz(0) is undefined)
  }
  inline void setEngaged(uint8_t key){
    if(key < 64){
      if(key < 32)
	(state[3] |= (1u<<key));
      else
	(state[2] |= (1u<<(key-32)));
    }else if(key < 96){
      (state[1] |= (1u<<(key-64)));
    }else
      (state[0] |= (1u<<(key-96)));
    // key < 64 ? state[0] |= (1<<key) 
    //   : state[1] |= (1<<(key-64));
  }
  inline void clearEngaged(uint8_t key){
    if(key < 64){
      if(key < 32)
	(state[3] &= ~(1u<<key));
      else 
	(state[2] &= ~(1u<<(key-32)));
    }else if(key < 96){
      (state[1] &= ~(1u<<(key-64)));
    }else
      (state[0] &= ~(1u<<(key-96)));
    // key < 64 ? state[0] &= ~(1<<key) 
    //   : state[1] &= ~(1<<(key-64));
  }
};

#endif /* defined(__BitState_h__) */
