#include "phone/runner.hpp"
#include <cassert>
#include <fstream>
#include <array>
using namespace saria;
std::vector<U> words(const char* name){
 std::ifstream f(name,std::ios::binary|std::ios::ate);assert(f);
 std::vector<U> data(f.tellg()/4);f.seekg(0);f.read((char*)data.data(),data.size()*4);return data;
}
int main(int argc,char** argv){
 assert(argc==3);
 auto table=words("entries.bin"),code=words("arm64.bin"),text=words("initial.bin");
 phone::Executable game(table,code);port::Emergency rescue;
 std::vector<unsigned char> ram(0x800000);
 U page[2048]{};const U* pages[4096]{};pages[256]=page;
 text[0x3c0/4]=0x30012002;text[0x3c4/4]=0x4770;
 text[0x3cc/4]=0x47706000;
 game.enableEmergency(rescue,{text.data(),(0x61cfb4-phone::base)/4});
 std::memcpy(ram.data(),text.data(),text.size()*4);
 game.indexThumb(0x2ff7bf,0x622ea4);
 rescue.log.openNew(argv[1]);
 Context init{};init.ram=ram.data();init.base=phone::base;init.size=ram.size();
 init.scheduled=true;init.remaining=4;init.r[1]=0x1003c1;init.thumb_pages=pages;
 for(int i=0;i<32;i++){
  auto c=init;
  assert(game.run(&c,0x622ea4)==timeslice && c.fault_pc==0x622ea8 && !c.missing_target && c.r[0]==3);
 }
 auto refused=init;refused.r[1]=0x1003cd;
 assert(game.run(&refused,0x622ea4)==bad_target);
 auto c=init;c.r[0]=c.r[4]=0x700000;c.r[1]=0x1003f9;c.remaining=6;
 U cursor=0x710000,ch=0x3042;
 transfer(c,0x70000c,c.r[1],4,false);transfer(c,0x700010,cursor,4,false);transfer(c,cursor,ch,2,false);
 assert(game.run(&c,0x622ea4)==timeslice && c.r[0]==ch);
 assert(rescue.slots==96 && !rescue.log.errors);
 constexpr U hole=~0u,ret=0xe12fff1e;
 std::array<U,4> source{0xe2844001,0xe2844001,ret,ret},partial{hole,hole,ret,ret};
 phone::GameOptions opt{};opt.flat_image=true;
 auto compiled=phone::compile_game(partial,opt);
 phone::Executable arm(compiled.offsets,compiled.words);port::Emergency state;
 arm.enableEmergency(state,source);state.log.openNew(argv[2]);
 Context a{};a.ram=(unsigned char*)source.data();a.base=phone::base;a.size=sizeof(source);
 a.scheduled=true;a.remaining=40;a.r[14]=0xfffffff0;
 assert(arm.run(&a,phone::base)==bad_target && a.r[4]==2 && state.slots==2 && !state.log.errors);
 // Simulate process loss before destructors, flush callbacks or Activity teardown.
 _exit(0);
}
