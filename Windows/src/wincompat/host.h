#pragma once
#include <ctime>
#include <sys/mman.h>
#include <fcntl.h>
#include <io.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cstdint>
#include <cmath>
#include <algorithm>
#undef small
#undef MemoryBarrier
#undef interface
#undef CreateEvent
#undef GetObject
#undef DrawText
#undef PlaySound
#undef LoadImage
#undef GetCurrentTime
#define O_CLOEXEC O_BINARY
#define O_NOFOLLOW 0
#define O_NONBLOCK 0
#define O_DIRECTORY 0
inline bool localtime_r(const time_t* t,tm* out){return localtime_s(out,t)==0;}
