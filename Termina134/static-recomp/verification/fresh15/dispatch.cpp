#include "phone/runner.hpp"
#include <cassert>
#include <fstream>
using namespace saria;
std::vector<U> words(const char* name){
 std::ifstream f(name,std::ios::binary|std::ios::ate);assert(f);
 std::vector<U> data(f.tellg()/4);f.seekg(0);f.read((char*)data.data(),data.size()*4);return data;
}
int main(){
 auto table=words("entries.bin"),code=words("arm64.bin"),text=words("initial.bin");
 phone::Executable game(table,code);port::Emergency rescue;
 std::vector<unsigned char> ram(0x800000);
 U page[2048]{};const U* pages[4096]{};pages[256]=page;
 // Artificial missing leaf and a real AOT BLX. No edits to prepared files.
 text[0x3c0/4]=0x30012002;text[0x3c4/4]=0x4770;
 game.enableEmergency(rescue,{text.data(),(0x61cfb4-phone::base)/4});
 for(int i=0;i<32;i++){
  Context c{};c.ram=ram.data();c.base=phone::base;c.size=ram.size();
  c.scheduled=true;c.remaining=4;c.r[1]=0x1003c1;c.thumb_pages=pages;
  assert(game.run(&c,0x622ea4)==timeslice && c.fault_pc==0x622ea8 && !c.missing_target && c.r[0]==3);
 }
 assert(rescue.slots==96);
 puts("PASS 32 missing Thumb calls through real ARM64 dispatcher");
}
