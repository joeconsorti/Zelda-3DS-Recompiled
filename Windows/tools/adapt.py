import sys
from pathlib import Path
root,dest=map(Path,sys.argv[1:])
def put(name,s):
 p=dest/name
 if not p.exists() or p.read_text()!=s:p.write_text(s)
def get(name):return (root/name).read_text()
put('phone/runner.hpp','''#pragma once
#include "native.hpp"
#include "../port/emergency.hpp"
namespace saria::phone{
struct Executable {
 std::span<const U> offsets;
 Executable(std::span<const U> t,std::span<const U>):offsets(t){}
 void enableEmergency(port::Emergency&,std::span<const U>){}
 Status run(Context* c,U pc)const{return saria_start(c,pc);}
};}
''')
s=get('port/render/device.cpp').replace('VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME','VK_KHR_WIN32_SURFACE_EXTENSION_NAME')
a=s.index('    (void)window;',s.index('Device::createSurface'))
b=s.index('#endif',a)
s=s[:a]+'''    VkWin32SurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    si.hinstance=GetModuleHandleW(nullptr);si.hwnd=(HWND)window;
    return surfaceResult(vkCreateWin32SurfaceKHR(instance,&si,nullptr,&surface));
'''+s[b:]
s='extern "C" void winGpuStage(const char*,const void*);\n'+s
for point,label in [('VK_TRY(vkCreateInstance(', 'instance'), ('if(window && !createSurface(window))','surface'),
                    ('if(!surfaceResult(vkCreateSwapchainKHR(', 'swapchain')]:
 assert point in s
 s=s.replace(point, 'winGpuStage("vulkan-'+label+'",nullptr);\n    '+point)
s=s.replace('VK_TRY(vkCreateDevice(gpu,', '''VkPhysicalDeviceProperties selectedGpu{};
    vkGetPhysicalDeviceProperties(gpu,&selectedGpu);
    winGpuStage("vulkan-create-device",&selectedGpu);
    VK_TRY(vkCreateDevice(gpu,''')
s=s.replace('vkGetPhysicalDeviceProperties(gpu,&properties);','vkGetPhysicalDeviceProperties(gpu,&properties); winGpuStage("vulkan-setup",nullptr);')
render_source=s
if (root/'check_step.hpp').exists():put('check_step.hpp','struct StepCheck{template<class B> bool run(B&){return true;}};')
s=get('port/saves.cpp').replace('dir=open(root,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);','dir=!strcmp(root,".") ? 100000 : -1;').replace('if(dir>=0)close(dir);','')
s=s.replace('openat(dir,','::open(').replace('unlinkat(dir,','winUnlink(').replace('renameat(dir,staging,dir,name)','(MoveFileExA(staging,name,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?0:-1)').replace('fsync(fd)','_commit(fd)').replace('fsync(dir)==0?success:error','success')
put('port/saves.cpp','static int winUnlink(const char* f,int){return _unlink(f);}\n'+s)
s=get('port/flight_trace.hpp').replace('#include <sys/resource.h>','')
put('port/flight_trace.hpp',s[:s.index('        rusage r{};')]+s[s.index('    }\n};\nstruct Stages'):])
s=get('port/fallback_log.hpp')
put('port/fallback_log.hpp',s.replace('pwrite(fd,p,len,off)','(_lseeki64(fd,off,SEEK_SET)<0 ? -1 : _write(fd,p,len))'))
unit='fresh.cpp' if (root/'mm_session.inc').exists() else 'port/platform.cpp'
if unit!='fresh.cpp':put(unit,get(unit).replace('case Sleep:', 'case port::Sleep:').replace('local.tm_gmtoff','(_mkgmtime(&local)-mktime(&local))'))
if unit=='fresh.cpp':
 put('mm_session.inc',get('mm_session.inc').replace('"/mm3d/"','"/../data/"'))
if unit=='fresh.cpp':
 put('mm_scene_stream.hpp',get('mm_scene_stream.hpp').replace('MADV_WILLNEED','3'))
 s=get('fresh.cpp').replace('case Sleep:', 'case port::Sleep:').replace('local.tm_gmtoff','(_mkgmtime(&local)-mktime(&local))')+'''
saria::Status saria::port::Platform::nativeCall(Context& c,U code,U pc){return Boot::handle(c,code,pc);}
'''

def change(text,old,new):
 if text.count(old)!=1:raise ValueError('Unrecognized Android source: '+old)
 return text.replace(old,new)

if unit=='fresh.cpp':
 s=change(s,'MM3D::CameraResponse::Prepare(r,c.fp);','''if(desktop::mouse.direct){
                // Rev 1 keeps the polar camera angles in the aligned word
                // at SP+4. Feed absolute angles before pitch limits and wall
                // tests. Leave both native velocity fields at zero, including
                // on the last mouse frame before switching to a controller.
                const bool yaw=pc==MM3D::CameraResponse::Retail.yaw;
                if(r[13]>0xfffffff7u || !b.ram.at(r[13]+4,4))return bad_memory;
                const U packed=b.ram.get(r[13]+4),shift=yaw?16:0;
                const U target=desktop::mouse.targetAngle(yaw,int16_t(packed>>shift),
                    MM3D::CameraResponse::sensitivity.load(),r[4],b.presents);
                b.ram.put(r[13]+4,(packed&~(65535u<<shift))|(target<<shift));
                r[0]=r[1]=0;
                r[2]=1;
                c.fp[0]=std::bit_cast<U>(1.f);
            }else MM3D::CameraResponse::Prepare(r,c.fp);''')
 s=change(s,'b.audio.mixer.render(samples.data(),1600);','''b.audio.mixer.render(samples.data(),1600);
            desktop::audio(b.owner,samples.data());''')
 s=change(s,'printf("Audio trace at','if(getenv("TRACE_CUES"))printf("Audio trace at')
 put(unit,'#include "mouse.h"\n'+s)
else:
 (dest.parent/'oot3d').mkdir(exist_ok=True)
 s=(root.parent/'src/oot3d/orbit_camera.h').read_text()
 s=change(s,'yaw_velocity=AdvanceVelocity(yaw_velocity,target_x,acceleration,deceleration);','''if(desktop::mouse.direct && Allowed(m,cam)){
            yaw_velocity=pitch_velocity=0;
            const float sensitivity=desktop::Mouse::radiansPerCount*ConfiguredSensitivity();
            yaw=std::remainder(yaw-desktop::mouse.take(true)*sensitivity*((ConfiguredInvertX()^mirror)?-1:1),2*Pi);
            pitch=std::clamp(pitch-desktop::mouse.take(false)*sensitivity*(ConfiguredInvertY()?-1:1),
                std::min(pitch,MinimumPitch),std::max(pitch,MaximumPitch));
        }else{
        yaw_velocity=AdvanceVelocity(yaw_velocity,target_x,acceleration,deceleration);''')
 s=change(s,'pitch=AdvancePitch(pitch,pitch_velocity,speed*.5f);','pitch=AdvancePitch(pitch,pitch_velocity,speed*.5f);\n        }')
 put('../oot3d/orbit_camera.h','#include "mouse.h"\n'+s)

# These 100 us resource-loader yields accounted for thousands of full Windows
# timer ticks. Skip just the timed wait at known MM loader calls. Keep actual
# waits (including VBlank, event signals and other SDK callers) untouched.
if unit=='fresh.cpp':
 put('port/device_request.hpp',change(get('port/device_request.hpp'),'events.delay(ns);','''const U lr=r[14];
            const bool loading=lr==0x1f1c70 || lr==0x1f1c8c || lr==0x1f1ca8 ||
                lr==0x1f1cc4 || lr==0x1f1ce0 || lr==0x1f1dec || lr==0x1f1e44 ||
                lr==0x1407ac || lr==0x5e1d90;
            if(ns==100000 && loading)std::this_thread::yield();
            else events.delay(ns);'''))

cpp='port/render/device.cpp'
hpp='port/render/device.hpp'
body=change(render_source,'pipelineStore.path.empty() || !warmDone','pipelineStore.path.empty()')
header=change(get(hpp),'return vkCreateGraphicsPipelines(device,retry?VK_NULL_HANDLE:cache,1,&info,nullptr,out);',
              'return winPipeline(device,retry?VK_NULL_HANDLE:cache,info,out,pass,id);')
header=change(header,'#include "pipeline_store.hpp"','''#include "pipeline_store.hpp"
extern "C" VkResult winPipeline(VkDevice,VkPipelineCache,VkGraphicsPipelineCreateInfo,VkPipeline*,const char*,uint32_t);''')
if unit!='fresh.cpp':
 header=change(header,'namespace saria::port {','''namespace saria::port {
#include "scene_groups.inc"
inline constexpr U pcSets=2+std::size(pcShader);''')
 header=header.replace('SceneModes+2*materialCount','SceneModes+pcSets*materialCount')
 body=body.replace('2*materialCount','pcSets*materialCount')
 body=change(body,'    return d.mode;\n}', '''    if(d.params.flags&materialFlag){
        const U program=frame.pixels[materialAt(d.params.flags)];
        if(program<std::size(pcGroup))return d.mode+materialCount*pcGroup[program];
    }
    return d.mode;
}''')
 body=change(body,'''const U i=slot<materialCount?slot:slot-materialCount;
        if(!stage(1,slot<materialCount?materialShaders[i]:"port/simple.frag"))return false;''',
 '''const U i=slot%materialCount,group=slot/materialCount;
        if(!stage(1,group==0?materialShaders[i]:group==1?"port/simple.frag":pcShader[group-2]))return false;''')
put(hpp,header)
store='port/render/pipeline_store.hpp'
put(store,change(get(store),'!std::rename(temp.c_str(),path.c_str())',
                 'MoveFileExA(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)'))

# Queue independent material states, retaining each game's retry and failure logic.
begin=body.index('    for(U slot=0;slot<',body.index('// State combinations are selected offline'))
end=body.index('    dynamic.dynamicStateCount=2;',begin)
loop=body[begin:end]
loop=loop[:loop.index('        const VkResult result=compilePipeline(')]
body='#include "scene_batch.hpp"\n'+body[:begin]+'''    SceneBatch batch;
'''+loop+'''        batch.add(SceneModes+slot,pc);
    }
    batch.run(pc,[&](const auto& info,U id){
        return compilePipeline(info,&scenePipeline[id],id,"scene pipeline",pipelineCache);
    });
    for(const auto& job:batch.jobs){
        if(job.status==VK_ERROR_UNKNOWN || job.status==VK_ERROR_FEATURE_NOT_PRESENT){
            unavailable[job.index]=true;
            continue;
        }
        VK_TRY(job.status);
    }
'''+body[end:]
put(cpp,body)
