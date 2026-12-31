// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI price hooks. Validate by fingerprint.
#pragma once
#include <array>
#include <cstdint>
namespace MM3D::Prices {
enum class Kind {Funds,Charge,NetReward,Fallback};
struct Site {std::uint32_t pc,word;Kind kind;std::uint64_t fingerprint;};
inline constexpr std::array<Site,39> Sites{{
    {0x299558,0xe1d004f0,Kind::Funds,0xd5a64551cc7fbd4cULL}, // fishing
    {0x2b5228,0xe1d004f0,Kind::Funds,0x4b4f7c4056ef813cULL}, // Honey and Darling
    {0x2b99d8,0xe1d004f0,Kind::Funds,0x8cceb2d7ee16d296ULL}, // bean salesman
    {0x2f5d70,0xe1d114f0,Kind::Funds,0xd57b0fa0ae0da984ULL}, // swamp gallery
    {0x30dfc8,0xe1d114f0,Kind::Funds,0xf74231406928ca29ULL}, // town gallery
    {0x39d570,0xe1d004f0,Kind::Funds,0xa53dc69302bc2580ULL}, // lottery
    {0x3dce08,0xe1d004f0,Kind::Funds,0xfa4150c1887bc5b4ULL}, // negotiated scrub purchase (150 or 100)
    {0x429094,0xe1d004f0,Kind::Funds,0x60364164b49b5102ULL}, // jumping game
    {0x42c58c,0xe1d004f0,Kind::Funds,0x24629d581afeea0fULL}, // Deku playground
    {0x447594,0xe1d004f0,Kind::Funds,0x92268006d5815ff4ULL}, // jar replacement
    {0x46ee3c,0xe1d1c4f0,Kind::Funds,0xc0a36b1f145c2a77ULL}, // script fees
    {0x546b80,0xe1d704f0,Kind::Funds,0x1dca72ad1543dc82ULL}, // ghost hut first
    {0x546e54,0xe1d004f0,Kind::Funds,0xd069055daa7adf80ULL}, // ghost hut repeat
    {0x2b2c98,0xe1d114f0,Kind::Funds,0xafc1a64ceaa8867eULL}, // scrub green potion first
    {0x2b2f2c,0xe1d114f0,Kind::Funds,0xb2768a55f1868356ULL}, // scrub green potion repeat
    {0x2d2e5c,0xe1d004f0,Kind::Funds,0x3a61dd40b55f7ecfULL}, // scrub beans first
    {0x2d31d0,0xe1d004f0,Kind::Funds,0x329922f2f8cc4807ULL}, // scrub beans repeat
    {0x2d4860,0xe1d114f0,Kind::Funds,0xc4691158a2876716ULL}, // scrub blue potion first
    {0x2d4af4,0xe1d114f0,Kind::Funds,0xb3275255f21cc2daULL}, // scrub blue potion repeat
    {0x2d7d68,0xe1d004f0,Kind::Funds,0xb6db6c65048d9f89ULL}, // scrub bomb bag first
    {0x2d8038,0xe1d004f0,Kind::Funds,0xb15ab781e89a5b1fULL}, // scrub bomb bag repeat
    {0x299568,0xeb00a031,Kind::Charge,0x943e83ced6573f66ULL}, // fishing
    {0x2b5240,0xeb0030fb,Kind::Charge,0xad2dc3b7329643d4ULL}, // Honey and Darling
    {0x2b9a50,0xeb001ef7,Kind::Charge,0x7c30ccd6326f151dULL}, // bean salesman
    {0x2f5e90,0xebff2de7,Kind::Charge,0x314710831029678bULL}, // swamp gallery
    {0x30e04c,0xebfecd78,Kind::Charge,0xb2f29b68b33905b6ULL}, // town gallery
    {0x39d5c0,0xebfc901b,Kind::Charge,0x39225a7008dcb89fULL}, // lottery
    {0x3dce6c,0xebfb91f0,Kind::Charge,0x7efb533e3e24044fULL}, // negotiated scrub purchase (150 or 100)
    {0x4290bc,0xebfa615c,Kind::Charge,0x019680809f07fd4eULL}, // jumping game
    {0x42c5b8,0xebfa541d,Kind::Charge,0x5cc94f8cfa5b2a6fULL}, // Deku playground
    {0x4475cc,0xebf9e818,Kind::Charge,0x5b6094f8a0026f5cULL}, // jar replacement
    {0x44787c,0xebf9e76c,Kind::Charge,0x7b34260174996adbULL}, // script fees
    {0x4775cc,0xebf92818,Kind::Charge,0x0885628aa157a4c7ULL}, // business scrubs
    {0x546c24,0xebf5ea82,Kind::Charge,0xb6767a1f25a1b2f5ULL}, // ghost hut first
    {0x546ea0,0xebf5e9e3,Kind::Charge,0xa2ae9f3260647feaULL}, // ghost hut repeat
    {0x447574,0xebf9e82e,Kind::NetReward,0x49b0073441c353f2ULL}, // jar game net reward
    {0x46a7f8,0x03a0700a,Kind::Fallback,0x0ffe5cffbfd0769aULL}, // Gorman race missing price
    {0x318c4c,0xe1d114f0,Kind::Funds,0xfa2be00c521f6c65ULL}, // dog race entry (payout stake unchanged)
    {0x318d0c,0xebfea248,Kind::Charge,0x1e5b0039c70731e8ULL}, // dog race entry (payout stake unchanged)
}};
}
