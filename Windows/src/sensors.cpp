// SPDX-License-Identifier: GPL-2.0-or-later
#include "sensors.hpp"
#include <windows.h>
#include <objbase.h>
#include <propkeydef.h>
#include <initguid.h>
#include <sensorsapi.h>
#include <sensors.h>
#include <cmath>
#include <chrono>
namespace desktop {
// Query Windows' already available sensors only. No permission dialog or
// device polling on the game thread. This worker exits on non-sensor PCs.
static ISensor* first(ISensorManager* manager,const GUID& type){
    ISensorCollection* list=nullptr;
    ISensor* sensor=nullptr;
    if(SUCCEEDED(manager->GetSensorsByType(type,&list))&&list){
        list->GetAt(0,&sensor);list->Release();
    }
    return sensor;
}
static bool readXYZ(ISensor* sensor,const PROPERTYKEY& key,float* out,float scale,SYSTEMTIME& stamp){
    ISensorDataReport* report=nullptr;
    if(!sensor||FAILED(sensor->GetData(&report))||!report)return false;
    bool ok=SUCCEEDED(report->GetTimestamp(&stamp));
    for(int i=0;i<3&&ok;i++){
        PROPVARIANT v{};PROPERTYKEY k=key;k.pid+=i;
        ok=SUCCEEDED(report->GetSensorValue(k,&v))&&(v.vt==VT_R4||v.vt==VT_R8);
        if(ok){
            out[i]=float(v.vt==VT_R4?v.fltVal:v.dblVal)*scale;
            ok=std::isfinite(out[i]);
        }
        PropVariantClear(&v);
    }
    report->Release();return ok;
}
void Sensors::run(){
    using namespace std::chrono;
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return;
    ISensorManager* manager=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_SensorManager,nullptr,CLSCTX_INPROC_SERVER,IID_ISensorManager,(void**)&manager))&&manager){
        auto gyro=first(manager,SENSOR_TYPE_GYROMETER_3D);
        auto accel=gyro?first(manager,SENSOR_TYPE_ACCELEROMETER_3D):nullptr;
        manager->Release();
        SYSTEMTIME last{};
        while(gyro&&!stop){
            if(!enabled){Sleep(30);continue;}
            Reading sample;SYSTEMTIME stamp{};
            if(!readXYZ(gyro,SENSOR_DATA_TYPE_ANGULAR_VELOCITY_X_DEGREES_PER_SECOND,sample.rate,.0174532925f,stamp)){
                Sleep(100);continue;
            }
            if(memcmp(&last,&stamp,sizeof(last))!=0){
                last=stamp;
                sample.ns=duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
                readXYZ(accel,SENSOR_DATA_TYPE_ACCELERATION_X_G,sample.gravity,-9.80665f,stamp);
                std::lock_guard guard(lock);
                if(enabled&&count<queue.size())queue[count++]=sample;
            }
            Sleep(8);
        }
        if(accel)accel->Release();if(gyro)gyro->Release();
    }
    CoUninitialize();
}
}
