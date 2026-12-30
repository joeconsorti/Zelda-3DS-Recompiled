#pragma once
#include <bcrypt.h>
inline bool SHA256(const unsigned char* data,size_t bytes,unsigned char* out){
    BCRYPT_ALG_HANDLE h{};
    if(bytes>UINT32_MAX||BCryptOpenAlgorithmProvider(&h,BCRYPT_SHA256_ALGORITHM,nullptr,0))return false;
    auto ok=BCryptHash(h,nullptr,0,const_cast<PUCHAR>(data),ULONG(bytes),out,32)==0;
    BCryptCloseAlgorithmProvider(h,0);return ok;
}
