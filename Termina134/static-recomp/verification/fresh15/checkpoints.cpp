#include "mm_classic.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
using namespace saria::port;
namespace fs=std::filesystem;
void damage(fs::path path){
 std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);
 assert(f);f.seekp(4);f.put(4);assert(f);
}
int main(int argc,char** argv){
 assert(argc==2);
 fs::path root=argv[1];
 assert(fs::is_empty(root));
 Saves store;assert(store.openDirectory(argv[1],true));
 for(int i=0;i<3;i++){
  auto path=ClassicStore::paths[i];
  ClassicStore::Bytes data(ClassicStore::size,0),result,prior;
  data[0]='M';data[1]='J';data[2]='R';data[3]=8;
  for(unsigned k:{1,2}){
   data[4]=k;
   unsigned crc=ClassicStore::checksum(data);
   data[ClassicStore::crc]=crc;data[ClassicStore::crc+1]=crc>>8;
   assert(store.write(path,data.data(),data.size())==Saves::success);
   if(k==1)prior=data;
  }
  damage(root/(path+6));
  assert(store.read(path,result)==Saves::success && !ClassicStore::valid(result));
  assert(store.readRecoverable(path,result)==Saves::success && result==data);
  damage(root/(".recover"+std::to_string(i)+".0"));
  assert(store.readRecoverable(path,result)==Saves::success && result==prior);
  assert(store.erase(path)==Saves::success);
  assert(store.readRecoverable(path,result)==Saves::missing && fs::is_empty(root));
 }
 assert(store.recovered==6 && store.backupErrors==0);
 puts("PASS 3 slots, newest and prior CRC recovery, erase isolation");
}
