// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "vendor/dekui/mm3d/recomp_guard.h"
#include "vendor/dekui/mm3d/price_hooks_data.h"
namespace saria::port {
// US 1.1 retail sites in DekUI's order. Nearby branch offsets are
// revision-specific, including the common wallet adjustment call.
struct PriceSite { U pc, word; std::uint64_t fingerprint; };
inline constexpr PriceSite retailPrices[]={
    {0x2993f4,0xe1d004f0, 0xd5a64551cc7fbd4cULL}, // 0x299558 Funds
    {0x2b5170,0xe1d004f0, 0x4b4f7c4056ef813cULL}, // 0x2b5228 Funds
    {0x2b9920,0xe1d004f0, 0x8cceb2d7ee16d296ULL}, // 0x2b99d8 Funds
    {0x2f5cb8,0xe1d114f0, 0xd57b0fa0ae0da984ULL}, // 0x2f5d70 Funds
    {0x30df14,0xe1d114f0, 0xf74231406928ca29ULL}, // 0x30dfc8 Funds
    {0x39d538,0xe1d004f0, 0xc32d9ee6b0653142ULL}, // 0x39d570 Funds
    {0x3dcf60,0xe1d004f0, 0xfa4150c1887bc5b4ULL}, // 0x3dce08 Funds
    {0x4291ec,0xe1d004f0, 0x60364164b49b5102ULL}, // 0x429094 Funds
    {0x42c6e4,0xe1d004f0, 0x24629d581afeea0fULL}, // 0x42c58c Funds
    {0x4476ec,0xe1d004f0, 0x92268006d5815ff4ULL}, // 0x447594 Funds
    {0x46ef94,0xe1d1c4f0, 0xc0a36b1f145c2a77ULL}, // 0x46ee3c Funds
    {0x546cf0,0xe1d704f0, 0x1dca72ad1543dc82ULL}, // 0x546b80 Funds
    {0x546fc4,0xe1d004f0, 0xd069055daa7adf80ULL}, // 0x546e54 Funds
    {0x2b2be0,0xe1d114f0, 0xafc1a64ceaa8867eULL}, // 0x2b2c98 Funds
    {0x2b2e74,0xe1d114f0, 0xb2768a55f1868356ULL}, // 0x2b2f2c Funds
    {0x2d2da4,0xe1d004f0, 0x3a61dd40b55f7ecfULL}, // 0x2d2e5c Funds
    {0x2d3118,0xe1d004f0, 0x329922f2f8cc4807ULL}, // 0x2d31d0 Funds
    {0x2d47a8,0xe1d114f0, 0xc4691158a2876716ULL}, // 0x2d4860 Funds
    {0x2d4a3c,0xe1d114f0, 0xb3275255f21cc2daULL}, // 0x2d4af4 Funds
    {0x2d7cb0,0xe1d004f0, 0xb6db6c65048d9f89ULL}, // 0x2d7d68 Funds
    {0x2d7f80,0xe1d004f0, 0xb15ab781e89a5b1fULL}, // 0x2d8038 Funds
    {0x299404,0xeb00a05c, 0x833f18c9d80be005ULL}, // 0x299568 Charge
    {0x2b5188,0xeb0030fb, 0xad2dc3b7329643d4ULL}, // 0x2b5240 Charge
    {0x2b9998,0xeb001ef7, 0x7c30ccd6326f151dULL}, // 0x2b9a50 Charge
    {0x2f5dd8,0xebff2de7, 0x314710831029678bULL}, // 0x2f5e90 Charge
    {0x30df98,0xebfecd77, 0x34ef8268680dd75bULL}, // 0x30e04c Charge
    {0x39d588,0xebfc8ffb, 0xdbcec1a3e13c927fULL}, // 0x39d5c0 Charge
    {0x3dcfc4,0xebfb916c, 0x18e3bf3ad816a97bULL}, // 0x3dce6c Charge
    {0x429214,0xebfa60d8, 0xc063ec6fa824177aULL}, // 0x4290bc Charge
    {0x42c710,0xebfa5399, 0xaffbe6761cfa3043ULL}, // 0x42c5b8 Charge
    {0x447724,0xebf9e794, 0x7365011f9e935088ULL}, // 0x4475cc Charge
    {0x4479d4,0xebf9e6e8, 0x191c920075aa1007ULL}, // 0x44787c Charge
    {0x477724,0xebf92794, 0x9c41f3c1eea4bbc3ULL}, // 0x4775cc Charge
    {0x546d94,0xebf5e9f8, 0x50819c3001e26137ULL}, // 0x546c24 Charge
    {0x547010,0xebf5e959, 0x09ab41260ded57acULL}, // 0x546ea0 Charge
    {0x4476cc,0xebf9e7aa, 0x42e8233ea74ecc06ULL}, // 0x447574 NetReward
    {0x46a950,0x3a0700a, 0x10863cffc043d9d2ULL}, // 0x46a7f8 Fallback
    {0x318b98,0xe1d114f0, 0xfa2be00c521f6c65ULL}, // 0x318c4c Funds
    {0x318c58,0xebfea247, 0x3051333a6d411191ULL}, // 0x318d0c Charge
};
static_assert(std::size(retailPrices)==MM3D::Prices::Sites.size());
inline constexpr U priceBase=0xfff200,changeWallet=0x2c157c;
inline constexpr bool priceOp(U op){return op>=priceBase && op-priceBase<std::size(retailPrices);}
inline constexpr bool priceCall(U index){
    using K=MM3D::Prices::Kind;
    auto kind=MM3D::Prices::Sites[index].kind;
    return kind==K::Charge || kind==K::NetReward;
}
inline U priceBinding(U pc,U word){
    if(pc<0x2993f4 || pc>0x547010)return 0;
    for(U i=0;i<std::size(retailPrices);++i)
        if(retailPrices[i].pc==pc && retailPrices[i].word==word)return priceBase+i;
    return 0;
}
template<class M> bool priceSitesMatch(M& m){
    for(U i=0;i<std::size(retailPrices);++i){
        const auto& s=retailPrices[i];
        if (!RecompGuard::matches(m, s.pc-8, 5, s.fingerprint)) return false;
        const U word=s.word;
        if(priceCall(i)){
            if((word>>24)!=0xeb || ((s.pc+8+(word<<2))&0x3ffffff)!=changeWallet)return false;
        }else if(word!=MM3D::Prices::Sites[i].word)return false;
    }
    return m.Read(changeWallet)==0xe59f100c && m.Read(changeWallet+4)==0xe1d122b4 &&
           m.Read(changeWallet+20)==0x7751d8;
}
}
