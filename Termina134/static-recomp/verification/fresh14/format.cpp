#include "phone/runner.hpp"
#include <fstream>
#include <map>
#include <array>
#include <cassert>
using namespace saria;
std::vector<U> readWords(const char* name){
 std::ifstream f(name,std::ios::binary|std::ios::ate);assert(f);
 std::vector<U> data(f.tellg()/4);f.seekg(0);f.read((char*)data.data(),data.size()*4);return data;
}
int main(){
 auto table=readWords("entries.bin"),code=readWords("arm64.bin");
 phone::Executable game(table,code);
 std::vector<unsigned char> ram(0x800000);
 std::map<U,std::array<U,2048>> slots;
 const U* pages[4096]{};
 std::ifstream targets("thumb.txt");
 for(U a,b;targets>>a>>b;){
 auto& page=slots[a>>12];U off=table[(b-phone::base)/4];
 if(off!=~0u){page[(a>>1)&2047]=off+1;pages[a>>12]=page.data();}
 }
 for(U value:{0x3042u,0u,0xffffu}){
 Context c{};c.base=phone::base;c.ram=ram.data();c.size=ram.size();c.thumb_pages=pages;
 c.r[0]=c.r[4]=0x700000;c.r[1]=0x1003f9;c.r[13]=0x810000;c.scheduled=true;c.remaining=6;
 U cursor=0x710000;transfer(c,0x70000c,c.r[1],4,false);transfer(c,0x700010,cursor,4,false);transfer(c,cursor,value,2,false);
 auto status=game.run(&c,0x622ea4);
 transfer(c,0x700010,cursor,4,true);
 fprintf(stderr,"status %d pc %x target %x lr %x r0 %x cursor %x remaining %llu\n",status,c.fault_pc,c.missing_target,c.r[14],c.r[0],cursor,(unsigned long long)c.remaining);
 assert(status==timeslice && c.fault_pc==0x622ea8 && cursor==0x710002 && value==c.r[0]);
 }

 Context c{};c.base=phone::base;c.ram=ram.data();c.size=ram.size();c.thumb_pages=pages;
 c.r[0]=0x710000;c.r[1]=0x720000;c.r[2]=0x730000;c.r[3]=0x100429;c.r[13]=0x810000;c.r[14]=0xcafebabe;c.scheduled=true;c.remaining=10000;
 U out=0x740000,end=out+64,val=0x3042;
 transfer(c,0x720000,out,4,false);transfer(c,0x720004,end,4,false);transfer(c,0x710000,val,4,false);
 auto st=game.run(&c,0x100403);
 transfer(c,out,val,2,true);
 fprintf(stderr,"wrapper status %d pc %x target %x lr %x r0 %x out %x remaining %llu\n",st,c.fault_pc,c.missing_target,c.r[14],c.r[0],val,(unsigned long long)c.remaining);
 assert(c.missing_target==0xcafebabe && val==0x3042);
}
