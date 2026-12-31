#include "port/thumb_recovery.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
int main(){
 constexpr U base=0x100000;
 U bank[2048]{},entries[]{0,4,8,12};
 const U* pages[4096]{};pages[256]=bank;
 unsigned char bytes[16]{};
 Context c{};c.scheduled=true;c.remaining=50;c.ram=bytes;c.size=16;c.base=base;
 c.thumb_pages=pages;c.r[14]=base+12;c.fault_pc=base+8;c.missing_target=base+1;
 c.r[1]=base+12;bytes[12]=0x42;bytes[13]=0x30;
 auto test=[&](U a,U b,U result,U flags){
  Context t=c;U code[]{a,b};
  std::memcpy(bytes,code,sizeof code);
  assert(port::thumbLeaf(t,code,entries,base)==3);
  assert(t.r[0]==result&&t.flags==flags&&t.fault_pc==base+12&&!t.missing_target);
 };
 test(0x30012002,0x4770,3,0);
 test(0x38012000,0x4770,~0u,0x80000000);
 test(0x30018808,0x4770,0x3043,0);
 auto reject=[&](Context t,U a){
  Context old=t;U code[]{a,0x4770};
  std::memcpy(bytes,code,sizeof code);
  assert(!port::thumbLeaf(t,code,entries,base));
  assert(!memcmp(&old,&t,sizeof(t))&&bytes[12]==0x42);
 };
 reject(c,0x60082000);reject(c,0xdf002000);
 auto t=c;t.remaining=2;reject(t,0x30012002);
 t=c;t.r[1]=base+16;reject(t,0x30018808);
 t=c;t.r[14]=0;reject(t,0x30012002);
 bank[1]=1;reject(c,0x30012002);bank[1]=0;
 for(U op=0;op<=65535;++op){
  t=c;U code[]{op|0x47700000};
  std::memcpy(bytes,code,sizeof code);
  if(port::thumbLeaf(t,code,entries,base))assert(t.fault_pc==c.r[14]&&!t.missing_target);
  else assert(!memcmp(&c,&t,sizeof(t)));
 }
 puts("PASS Thumb leaf arithmetic, load, refusal, rollback and 65536 opcode safety sweep");
}
