// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to DekUI-v2.0.0. Project revision 2026-12-30.
// Adapted from DekUI. Read original text from the player’s own archive.
#pragma once
#include "dialogue_storage.h"
#include "mm3d/single_screen_text_data.h"
namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,13> FrenchReplacements{{
    {0x003e,414,0x147ef9cd786a57f3ULL,{::MM3D::LocalDialogue::storage+52470,324},{::MM3D::LocalDialogue::storage+52056,414},0x4d6a73eb96d1068bULL},
    {0x0043,302,0x9c1637019281e371ULL,{::MM3D::LocalDialogue::storage+53096,288},{::MM3D::LocalDialogue::storage+52794,302},0x038399371441bdf3ULL},
    {0x0078,568,0x89b7c31088cb3abbULL,{::MM3D::LocalDialogue::storage+54244,440},{::MM3D::LocalDialogue::storage+53676,568},0xce876a8b01263592ULL},
    {0x00ff,100,0xf685f4b244957b3cULL,{::MM3D::LocalDialogue::storage+54784,88},{::MM3D::LocalDialogue::storage+54684,100},0x98dfe312b908fb53ULL},
    {0x026b,568,0x0288954e818b22bfULL,{::MM3D::LocalDialogue::storage+55440,454},{::MM3D::LocalDialogue::storage+54872,568},0xb18fc455beb4cd09ULL},
    {0x0270,282,0xdf34de8fce7c37e4ULL,{::MM3D::LocalDialogue::storage+56578,244},{::MM3D::LocalDialogue::storage+56296,282},0x015e3fb490f38846ULL},
    {0x033f,956,0x9896bd950bcb5d00ULL,{::MM3D::LocalDialogue::storage+57778,888},{::MM3D::LocalDialogue::storage+56822,956},0x178eee741fd54291ULL},
    {0x09e3,232,0x808f8afc60ce1400ULL,{::MM3D::LocalDialogue::storage+77748,180},{::MM3D::LocalDialogue::storage+77516,232},0xb8f656d79397ef31ULL},
    {0x0e9b,96,0xf1536d991ef5e878ULL,{::MM3D::LocalDialogue::storage+86212,50},{::MM3D::LocalDialogue::storage+86116,96},0x480f18410c5a9eacULL},
    {0x1bae,160,0x310ccd5511541de9ULL,{::MM3D::LocalDialogue::storage+95816,134},{::MM3D::LocalDialogue::storage+95656,160},0x347e56da986b24a2ULL},
    {0x1d18,422,0x1316b3218d23e4a5ULL,{::MM3D::LocalDialogue::storage+99052,258},{::MM3D::LocalDialogue::storage+98630,422},0x3d5e459e5e131532ULL},
    {0x2056,132,0x2ea78ad06d353119ULL,{::MM3D::LocalDialogue::storage+99704,110},{::MM3D::LocalDialogue::storage+99572,132},0xbd3b01b2b133b234ULL},
    {0x575b,50,0x967faf7db499acacULL,{::MM3D::LocalDialogue::storage+109254,18},{::MM3D::LocalDialogue::storage+109204,50},0x349a4648e36cb635ULL},
}};
}

namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,4> StickFrenchReplacements{{
    {0x0043,302,0x9c1637019281e371ULL,{::MM3D::LocalDialogue::storage+53384,292},{::MM3D::LocalDialogue::storage+52794,302},0xa11ab9e5908bd563ULL},
    {0x026b,568,0x0288954e818b22bfULL,{::MM3D::LocalDialogue::storage+55894,402},{::MM3D::LocalDialogue::storage+54872,568},0xfb85d51956524ccaULL},
    {0x09e3,232,0x808f8afc60ce1400ULL,{::MM3D::LocalDialogue::storage+77928,176},{::MM3D::LocalDialogue::storage+77516,232},0x0e337f385e613248ULL},
    {0x1d18,422,0x1316b3218d23e4a5ULL,{::MM3D::LocalDialogue::storage+99310,262},{::MM3D::LocalDialogue::storage+98630,422},0xa35291ecba5f5113ULL},
}};
}

namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,13> SpanishReplacements{{
    {0x003e,370,0x378e787626ade55fULL,{::MM3D::LocalDialogue::storage+110584,280},{::MM3D::LocalDialogue::storage+110214,370},0x82933d7df89b8b97ULL},
    {0x0043,294,0x62976baf84a1f0c0ULL,{::MM3D::LocalDialogue::storage+111158,266},{::MM3D::LocalDialogue::storage+110864,294},0x91689fd2286587adULL},
    {0x0078,512,0x550a2293539385b9ULL,{::MM3D::LocalDialogue::storage+112206,416},{::MM3D::LocalDialogue::storage+111694,512},0x903b85eb9adc07c6ULL},
    {0x00ff,110,0x685dba81e5baad4eULL,{::MM3D::LocalDialogue::storage+112732,78},{::MM3D::LocalDialogue::storage+112622,110},0x5ce283fcb8679607ULL},
    {0x026b,602,0x0d93c8c6c47724a9ULL,{::MM3D::LocalDialogue::storage+113412,454},{::MM3D::LocalDialogue::storage+112810,602},0x710d8bffc808a36fULL},
    {0x0270,228,0xbee2787d9c422180ULL,{::MM3D::LocalDialogue::storage+114510,184},{::MM3D::LocalDialogue::storage+114282,228},0x7e3cc4a1d5ba78d0ULL},
    {0x033f,880,0xc731de5cd13c9666ULL,{::MM3D::LocalDialogue::storage+115574,804},{::MM3D::LocalDialogue::storage+114694,880},0xd5351fa9750ba416ULL},
    {0x09e3,210,0x2aaa8a6d4f6dccb6ULL,{::MM3D::LocalDialogue::storage+133924,180},{::MM3D::LocalDialogue::storage+133714,210},0xf8ead5b1a7d1aca7ULL},
    {0x0e9b,116,0x35d30a0c102db40bULL,{::MM3D::LocalDialogue::storage+142426,48},{::MM3D::LocalDialogue::storage+142310,116},0xf37c03e6c66d10cfULL},
    {0x1bae,178,0xeca660a949f654e3ULL,{::MM3D::LocalDialogue::storage+152156,162},{::MM3D::LocalDialogue::storage+151978,178},0x45edaaa7617c5e56ULL},
    {0x1d18,250,0xdb067fc12eb745aaULL,{::MM3D::LocalDialogue::storage+155250,232},{::MM3D::LocalDialogue::storage+155000,250},0xdd6c9ce19d06a797ULL},
    {0x2056,124,0x62b4b9f346140d35ULL,{::MM3D::LocalDialogue::storage+155852,104},{::MM3D::LocalDialogue::storage+155728,124},0x262fb3a0fa799092ULL},
    {0x575b,44,0x3d417c5fc3fde4a2ULL,{::MM3D::LocalDialogue::storage+165754,22},{::MM3D::LocalDialogue::storage+165710,44},0xdc71bd3171ea1473ULL},
}};
}

namespace MM3D::SingleScreenText {
inline constexpr std::array<Replacement,4> StickSpanishReplacements{{
    {0x0043,294,0x62976baf84a1f0c0ULL,{::MM3D::LocalDialogue::storage+111424,270},{::MM3D::LocalDialogue::storage+110864,294},0x2f4441f1bc92a259ULL},
    {0x026b,602,0x0d93c8c6c47724a9ULL,{::MM3D::LocalDialogue::storage+113866,416},{::MM3D::LocalDialogue::storage+112810,602},0x7515395c04dd5959ULL},
    {0x09e3,210,0x2aaa8a6d4f6dccb6ULL,{::MM3D::LocalDialogue::storage+134104,176},{::MM3D::LocalDialogue::storage+133714,210},0x15fb4ff3568107e4ULL},
    {0x1d18,250,0xdb067fc12eb745aaULL,{::MM3D::LocalDialogue::storage+155482,246},{::MM3D::LocalDialogue::storage+155000,250},0xa870a6591aad8867ULL},
}};
}
