// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <atomic>
#include <bit>
#include <type_traits>
#include <cstring>

namespace saria {
using U = std::uint32_t;
using Wide = std::uint64_t;
enum Status : U { ok, invalid_input, bad_memory, bad_return, limit, host_failure, bad_target, branch_request, kernel_call, timeslice, unsupported };
using Service = bool (*)(void*, U, U*); // service number, r0..r3 in/out
// Indexed by the upper 12 bits of a game data pointer. Each populated
// entry describes the whole allocation so a span can cross bucket edges.
struct NativeRange {
    unsigned char* data{};
    U first{},length{};
    static constexpr U count=512;
    static unsigned char* resolve(const NativeRange* map,U addr,Wide bytes){
        U bucket=addr>>20;
        if(!bytes && addr && !(addr&0xfffff) &&
           (bucket>=count || !map[bucket].data))--bucket;
        if(bucket>=count)return nullptr;
        const auto& r=map[bucket];
        const U offset=addr-r.first;
        if(!r.data || addr<r.first || offset>r.length || bytes>r.length-offset)return nullptr;
        return r.data+offset;
    }
};
struct Context {
    U r[15]{}; // r0..r14. PC reads are constants in emitted code.
    U flags{}; // NZCV, bits 31:28
    unsigned char* ram{};
    U base{}, size{};
    Service service{};
    void* opaque{};
    Wide remaining{}; // caller's instruction ceiling, including skipped predicates
    U fault_pc{};
    U fp[32]{}, fp_flags{}; // S0-S31, also D0-D15, and floating compare NZCV
    U fp_mode{}, tls{}, exclusive_addr{}, exclusive_width{}, exclusive_value{};
    U missing_target{};
    U extra_flags{}; // Q and GE
    // Production host. Keep all bridge.S offsets above this extension stable.
    unsigned char* const* read_pages{};
    bool (*access)(void*,U,U&,U,bool){};
    bool (*reservation)(void*,U,U,U&,U,bool){};
    U svc{};
    bool scheduled{};
    Wide dispatched{}; // Guest slots entered after scheduler checks, including predicated slots.
    const unsigned char* permissions{}; // null while exclusive reservations are active
    // Only the standalone port binds this callback. Keep it after all
    // assembly-visible fields so other targets retain their existing ABI.
    Status (*native_call)(Context&,U,U){};
    // Standalone renderer's 96 vec4 rows. The host counter is per entry.
    float (*uniform_rows)[4]{};
    Wide uniform_copies{};
    // Optional native allocations for the standalone Android port.
    const NativeRange* ranges{};
    U exclusive_high{};
    const U* const* thumb_pages{}; // low 16 MiB, 2048 halfword entries per populated page
    U continuation{}; // explicit branch target for a redirected native site
};
// Scalar default-NaN and flush-to-zero. Raw moves bypass arithmetic conversion.
template<class T> inline T fp_normalize(const Context& c,T v) {
    if (!c.fp_mode) return v;
    using Bits = std::conditional_t<sizeof(T)==4,U,Wide>;
    constexpr Bits sign = Bits(1) << (sizeof(T)*8-1);
    constexpr Bits inf = sizeof(T)==4 ? Bits(0x7f800000) : Bits(0x7ff0000000000000ULL);
    constexpr Bits min_normal = sizeof(T)==4 ? Bits(0x800000) : Bits(0x10000000000000ULL);
    Bits b=std::bit_cast<Bits>(v);
    if ((c.fp_mode & (1u<<24)) && (b & ~sign)<min_normal) b &= sign;
    if ((c.fp_mode & (1u<<25)) && (b & ~sign)>inf) b = inf | (min_normal>>1);
    return std::bit_cast<T>(b);
}
template<class T> inline T fp_read(const Context& c, U i) {
    T v;
    std::memcpy(&v,c.fp+i,sizeof(v));
    return fp_normalize(c,v);
}
template<class T> inline void fp_write(Context& c, U i, T v) {
    v=fp_normalize(c,v);
    std::memcpy(c.fp+i,&v,sizeof(v));
}
template<bool Signed> inline U fp_truncate(double x) {
    if (x != x) return 0;
    if constexpr (Signed) {
        if (x <= -2147483648.0) return 0x80000000u;
        if (x >= 2147483648.0) return 0x7fffffffu;
        return U(std::int32_t(x));
    }
    if (x <= 0) return 0;
    if (x >= 4294967296.0) return 0xffffffffu;
    return U(x);
}
inline unsigned char* memorySpan(const Context& c,U addr,U width) {
    if(c.ranges)return NativeRange::resolve(c.ranges,addr,width);
    if(!c.ram || addr<c.base || width>c.size || addr-c.base>c.size-width)return nullptr;
    return c.ram+(addr-c.base);
}
inline bool transfer(Context& c, U addr, U& reg, U width, bool load) {
    auto* p=memorySpan(c,addr,width);
    if(!p)return false;
    if (load) {
        reg = 0;
        for (U i=0; i<width; ++i) reg |= U(p[i]) << (8*i);
    } else {
        if (c.exclusive_width && Wide(addr)<Wide(c.exclusive_addr)+c.exclusive_width &&
            Wide(c.exclusive_addr)<Wide(addr)+width) c.exclusive_width=0;
        for (U i=0; i<width; ++i) p[i] = static_cast<unsigned char>(reg >> (8*i));
    }
    return true;
}
// Single-owner RAM. The host clears reservations on a context switch.
inline bool exclusive(Context& c,U addr,U width,U& dst,U value,bool load) {
    U current{};
    if ((addr & (width-1)) || !transfer(c,addr,current,width,true)) return false;
    if (load) {
        dst=current;
        c.exclusive_addr=addr;
        c.exclusive_width=width;
        c.exclusive_value=current;
    } else {
        const bool match=c.exclusive_width==width && c.exclusive_addr==addr && current==c.exclusive_value;
        c.exclusive_width=0;
        if (match) transfer(c,addr,value,width,false);
        dst=match ? 0 : 1;
    }
    return true;
}
struct Shift { U value, carry; };
// A32 register shifts use the low byte, with special cases at and above 32.
// Immediate LSR/ASR #0 mean #32 and immediate ROR #0 means RRX.
template<unsigned Kind, bool Immediate>
inline Shift shift(U v, U amount, U old) {
    amount &= 255;
    if (!amount) {
        if (!Immediate || Kind == 0) return {v, old};
        if (Kind == 3) return {(old << 31) | (v >> 1), v & 1};
        amount = 32;
    }
    if constexpr (Kind == 0) {
        if (amount >= 32) return {0, amount == 32 ? v & 1 : 0};
        return {v << amount, (v >> (32 - amount)) & 1};
    } else if constexpr (Kind == 1) {
        if (amount >= 32) return {0, amount == 32 ? v >> 31 : 0};
        return {v >> amount, (v >> (amount - 1)) & 1};
    } else if constexpr (Kind == 2) {
        if (amount >= 32) return {0u - (v >> 31), v >> 31};
        return {U(std::int32_t(v) >> amount), (v >> (amount - 1)) & 1};
    } else {
        amount &= 31;
        U result = amount ? (v >> amount) | (v << (32 - amount)) : v;
        return {result, result >> 31};
    }
}
inline U nz(U v) { return (v & 0x80000000u) | (v ? 0u : 0x40000000u); }
inline U add(Context& c, U a, U b, U carry, bool update) {
    const Wide sum = Wide(a) + b + carry;
    const U v = U(sum);
    if (update) c.flags = nz(v) | U((sum >> 32) << 29) |
        ((~(a ^ b) & (a ^ v) & 0x80000000u) >> 3);
    return v;
}
inline Status fail(Context& c, U pc, Status status) {
    c.fault_pc = pc;
    return status;
}
extern "C" __attribute__((visibility("default"))) Status saria_run(Context*);
// Only generated when linked_calls is enabled. Use a fresh Context for each thread.
extern "C" __attribute__((visibility("default"))) Status saria_start(Context*, U);
} // namespace saria
