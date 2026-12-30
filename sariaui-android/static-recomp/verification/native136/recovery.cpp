// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../port/arm_recovery.hpp"
#include "../../port/flight_trace.hpp"
#include "../../port/emergency.hpp"
#include "../../port/saves.hpp"
#include "../../port/render/pipeline_store.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <filesystem>
using namespace saria;
using namespace saria::port;
namespace fs=std::filesystem;
int main(int argc,char** argv){
    assert(argc==3);
    fs::path work(argv[1]);
    fs::create_directories(work/"oot-reports");
    PipelineStore cache;
    cache.path=work/"driver.cache";
    VkPhysicalDeviceProperties d{};d.vendorID=4;d.deviceID=5;d.pipelineCacheUUID[1]=17;
    cache.identify(d);
    std::vector<unsigned char> data(128,8);
    memcpy(data.data(),&cache.expected,sizeof cache.expected);
    assert(cache.save(data) && cache.load()==data);
    ++d.pipelineCacheUUID[1];cache.identify(d);
    assert(cache.load().empty());
    --d.pipelineCacheUUID[1];cache.identify(d);
    std::ofstream(cache.path,std::ios::app).put('x');
    assert(cache.load().empty());
    assert(cache.save(data));fs::resize_file(cache.path,40);
    assert(cache.load().empty());
    Saves saves;
    assert(saves.openDirectory(work.c_str()));
    std::ifstream f(argv[2],std::ios::binary);
    std::vector<unsigned char> valid(std::istreambuf_iterator<char>(f),{});
    assert(valid.size()==5340);
    const auto path="data:/save00.bin";
    assert(saves.write(path,valid.data(),valid.size())==Saves::success);
    auto bad=valid;bad[31]^=1;
    std::ofstream(work/"save00.bin",std::ios::binary).write((char*)bad.data(),bad.size());
    std::vector<unsigned char> copy;
    assert(saves.readRecoverable(path,copy)==Saves::success && valid==copy && saves.recovered==1);
    assert(saves.read(path,copy)==Saves::success && copy==bad);
    assert(saves.erase(path)==Saves::success && saves.readRecoverable(path,copy)==Saves::missing);
    assert(!fs::exists(work/".recover0.0") && !saves.backupErrors);
    constexpr U base=0x100000,none=~0u;
    const U words[]={0xeb000000,0xe12fff1e,0xe3a00008,0xe2800003,0xe12fff1e};
    U ram[5];memcpy(ram,words,sizeof words);
    const U entries[]={0,1,none,none,none};
    Context c{};c.ram=(unsigned char*)ram;c.base=base;c.size=sizeof words;
    c.fault_pc=base;c.missing_target=base+8;c.r[14]=base+4;
    assert(!armLeaf(c,words,entries,base,2)&&!c.r[0]);
    ram[4]^=1;
    assert(!armLeaf(c,words,entries,base,3)&&!c.r[0]);
    ram[4]^=1;
    assert(armLeaf(c,words,entries,base,3)==3 && c.r[0]==11 && c.fault_pc==base+4 && !c.missing_target);
    FallbackLog log;
    log.openNew((work/"oot-reports/1234567890123.cpu").c_str());
    for(int i=0;i<7;++i)log.record(FallbackLog::Arm,base+8,base,base+4,3,ok,words,base);
    log.record(FallbackLog::Arm,0xffff0000,base,base+4,0,bad_target,words,base);
    log.record(FallbackLog::Interpreter,base+8,base,base+4,3,ok,words,base);
    assert(!log.errors);
    diag::Trace trace;
    trace.games.push({2,81,80,140000});
    trace.renders.push({3,81,0,12,10,20,175000});
    trace.event(80,5,0x01000014,1);
    std::vector<unsigned char> bytes(trace.bytes);
    int used=trace.snapshot(bytes.data(),bytes.size());
    assert(used>0);
    std::ofstream(work/"trace",std::ios::binary).write((const char*)bytes.data(),used);
    std::ofstream(work/"oot-reports/1234567890123.events")<<"1234567890123 START\n";
    puts("PASS cache round-trip, UUID mismatch, corrupt cache, save recovery, deletion, safe ARM leaf and bounds");
    fflush(stdout);
    _Exit(73); // hard termination, bypass all destructors
}
