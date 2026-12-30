// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
inline bool IsCreateThread(Word word) {
    return (word >> 28) < 15 && (word & 0x0fffffff) == 0x0f000008;
}

inline std::optional<Word> DecodeExitService(Word word) {
    if ((word >> 28) == 15) return {};
    switch (word & 0x0fffffff) {
    case 0x0f000003: return 3; // ExitProcess
    case 0x0f000009: return 9; // ExitThread
    default: return {};
    }
}

// These services use the locked kernel's normal register ABI and have a sequential
// continuation, even when the calling thread waits. CreateThread and exits have
// different control flow and are handled separately by the module compiler.
inline std::optional<Word> DecodeReturningService(Word instruction) {
    if ((instruction >> 28) == 15 || (instruction & 0x0f000000) != 0x0f000000) return {};
    const Word immediate = instruction & 0x00ffffff;
    switch (immediate) {
    case 0x01: // ControlMemory (the kernel only grants read/write here)
    case 0x02: // QueryMemory
    case 0x0a: // SleepThread
    case 0x0b: // GetThreadPriority
    case 0x13: // CreateMutex
    case 0x14: // ReleaseMutex
    case 0x15: // CreateSemaphore
    case 0x16: // ReleaseSemaphore
    case 0x17: // CreateEvent
    case 0x18: // SignalEvent
    case 0x19: // ClearEvent
    case 0x1f: // MapMemoryBlock
    case 0x20: // UnmapMemoryBlock
    case 0x21: // CreateAddressArbiter
    case 0x22: // ArbitrateAddress
    case 0x23: // CloseHandle
    case 0x24: // WaitSynchronization1
    case 0x25: // WaitSynchronizationN
    case 0x27: // DuplicateHandle
    case 0x28: // GetSystemTick
    case 0x29: // GetHandleInfo
    case 0x2a: // GetSystemInfo
    case 0x2b: // GetProcessInfo
    case 0x2c: // GetThreadInfo
    case 0x2d: // ConnectToPort
    case 0x32: // SendSyncRequest
    case 0x35: // GetProcessId
    case 0x36: // GetProcessIdOfThread
    case 0x37: // GetThreadId
    case 0x38: // GetResourceLimit
    case 0x3a: // GetResourceLimitCurrentValues
    case 0x3c: // Break (the Build 76 handler logs the exception and returns)
        return immediate;
    default:
        return {};
    }
}

inline void EmitKernelService(Word immediate, std::vector<Word>& code) {
    constexpr auto slot = offsetof(NativeMemory, query_kernel) / sizeof(void*);
    // PC already points to the continuation. The linked SariaUI kernel reads
    // and writes this core's real register state and applies its clock cost.
    code.push_back(0xb40000c3); // cbz x3,failed
    code.push_back(0xf9400070 | (slot << 10)); // ldr x16,[x3,#query_kernel]
    code.push_back(0xb4000090); // cbz x16,failed
    code.push_back(0x52800001 | (immediate << 5)); // mov w1,#immediate
    code.push_back(0xf9400060); // ldr x0,[x3] (process context)
    code.push_back(0xd61f0200); // br x16
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0); // ret
}
} // namespace OOT3D::NativePrototype
