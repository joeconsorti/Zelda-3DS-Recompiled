// SPDX-License-Identifier: GPL-2.0-or-later
// Check both pose orientations against the generated immutable material table.
#include "../mm_scene.hpp"
#include <cstdio>
using namespace saria::port;
int main(){
    unsigned reversed=0, twoSided=0;
    for(unsigned i=0;i<materialCount;++i){
        auto expected=materialStates[i];
        Draw d{};
        d.mode=SceneMode(SceneModes+i);
        auto& m=d.params.model;
        // A cyclic rotation gives zero diagonal entries. A diagonal-only
        // sign check would miss the mirror in the second pose.
        m[0][1]=m[1][2]=m[2][0]=0.01f;
        if(!MmScene::poseWinding(d) || d.mode!=SceneModes+i)return 1;
        m[0][1]=-0.01f;
        if(!MmScene::poseWinding(d))return 2;
        if(expected.cull){
            expected.cull=3-expected.cull;
            ++reversed;
        }else ++twoSided;
        const auto k=unsigned(d.mode)-SceneModes;
        if(k>=materialCount || !(materialStates[k]==expected))return 3;
    }
    printf("Pose winding %u reversed, %u two-sided, %u unchanged positive\n",
           reversed,twoSided,materialCount);
    return reversed && twoSided ? 0 : 4;
}
