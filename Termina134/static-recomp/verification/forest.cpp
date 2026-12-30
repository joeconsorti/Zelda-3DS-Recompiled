// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_colors.hpp"
#include <cassert>
using namespace saria;
using namespace saria::port;

static void checkSkyDepth(){
    Draw glow{};
    glow.mode=SceneMode(SceneModes+6);
    glow.count=360;
    U sky[materialWords]{};
    sky[0]=14;
    sky[1]=7;
    sky[2]=0xff800001u;
    sky[layerStart]=preparedTexture|441719952u/4;
    const float offset=sceneDepthBias(glow,sky,1.f);
    assert(offset==-1.f);
    assert(sceneDepthBias(glow,sky,256.f)==-128.f);

    // Projected distances from the far plane in D16 units, sampled in
    // five gaps between trees during the first close-up. Larger is nearer.
    constexpr float gaps[][2]={{54.589f,54.909f},{55.580f,55.904f},
                               {52.585f,52.897f},{59.552f,59.904f},{61.574f,61.934f}};
    auto code=[](float value){return U(value+.5f);};
    for(auto [back,front]:gaps){
        assert(code(front-sceneDepthBias(sky[2]))==code(back));
        assert(code(front-offset)>code(back));
    }

    // The solid sky shares the texture. Neither it nor unrelated
    // additive draws with an identical fragment word may be shifted.
    Draw backdrop{};
    backdrop.mode=SceneModes;
    backdrop.count=498;
    U solid[materialWords]{};
    solid[0]=242;
    solid[1]=7;
    solid[2]=1;
    solid[layerStart]=sky[layerStart];
    assert(sceneDepthBias(backdrop,solid,1.f)==0);
    assert(sceneDepthBias(backdrop,sky,1.f)==-.5f);
    sky[layerStart]=preparedTexture|441998480u/4;
    assert(sceneDepthBias(glow,sky,1.f)==-.5f);
    sky[layerStart]=preparedTexture|441719952u/4;
    glow.count=498;
    assert(sceneDepthBias(glow,sky,1.f)==-.5f);
    glow.count=360;
    glow.mode=SceneMode(SceneModes+2);
    assert(sceneDepthBias(glow,sky,1.f)==-.5f);
}

int main(){
    static_assert(materialBaseCount>2,"Use the generated MM material table");
    checkSkyDepth();
    Draw tree{};
    tree.mode=SceneMode(SceneModes+2);
    tree.params.texel=preparedTexture|441998480u/4;
    tree.params.width=tree.params.height=256;
    tree.count=144;
    MaterialData data{};
    data.program=242;
    data.layers[0].matrix[1][3]=-1;
    MmColors::forest(tree,data);
    assert(data.layers[0].matrix[1][3]==0 && (tree.sampling&0xf00)==0x800);
    assert(tree.sampling==data.layers[0].sampling);
    tree.params.texel=preparedTexture|441736336u/4;
    MmColors::forest(tree,data);
    assert(data.layers[0].matrix[1][3]==0 && (tree.sampling&0xf00)==0xa00);

    for(U program:{400u,614u,632u,634u})for(U amount:{1u,152u,255u}){
        Draw body{};
        body.mode=SceneMode(SceneModes+2);
        body.params.texel=preparedTexture|91722912u/4;
        body.sampling=0x8080;
        data.program=program;
        data.colors[0]=amount<<24;
        data.colors[4]=0xff125678;
        MmColors::forest(body,data);
        if(program==634 || amount==255){
            assert(body.mode==SceneModes+2 && data.colors[4]==0xff125678);
            assert(body.sampling==0x8080);
        }else{
            auto state=materialStates[body.mode-SceneModes];
            assert(state.blend && !state.write);
            U coverage=amount==1?0:amount;
            assert(data.colors[4]==((coverage<<24)|0x125678));
            assert(body.sampling==(0x8000|128*coverage/255));
        }
    }
}
