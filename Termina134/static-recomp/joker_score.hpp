// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/audio.hpp"
#include "port/sound_archive.hpp"
namespace saria {
// Only the two interactive scores have more than one instrument track.
// CSTM has no track table for these files. The references, per-track
// levels and assignments live in the streaming archive's INFO section.
struct JokerScore {
    port::Sequence music;
    std::vector<int16_t> stems;
    bool load(const unsigned char* pcm,Wide bytes,U volume,
              const unsigned char* archive,Wide length,U index){
        if(!music.notes.empty() || volume>127)return false;
        port::Clip clip{};
        music.group=8;
        if(port::Mixer::readPcm(clip,pcm,bytes)){
            music.notes.push_back({0,~0u,clip,volume/127.f,0.f,1.f});
            return true;
        }
        if(!pcm || bytes<32 || memcmp(pcm,"JOKMULT1",8) || bytes>64*1024*1024)return false;
        U hdr[6];memcpy(hdr,pcm+8,sizeof(hdr));
        const U frames=hdr[0],channels=hdr[2];
        if((channels!=7 && channels!=8) || !frames || 32+2ull*channels*frames!=bytes ||
           hdr[1]<1000 || hdr[1]>192000 || hdr[4]>1 || (hdr[4] && hdr[3]>=frames) || hdr[5])return false;
        port::SoundBlocks blocks{};
        if(!port::validSoundArchive(archive,length,&blocks,0x02030200) || blocks.info>=blocks.files)return false;
        const auto* info=archive+blocks.info;
        const U limit=blocks.files-blocks.info;
        auto word=[&](Wide p){
            U value=~0u;
            if(p+4<=limit)memcpy(&value,info+p,4);
            return value;
        };
        const Wide sounds=word(4);
        if(index>=140 || word(sounds)!=140)return false;
        const Wide entry=sounds+word(sounds+8+8*index);
        const Wide details=entry+word(entry+16);
        const Wide table=details+word(details+8);
        if(word(entry+12)!=0x2201 || word(details)!=(channels<<16|15) ||
           word(details+4)!=0x101 || word(table)!=4)return false;
        // Split once on the producer. The unchanged stereo mixer consumes
        // four ordinary notes at the same sample time, with no callback copy.
        port::Sequence out;
        out.group=music.group;
        stems.resize(frames*channels);
        U cursor=0,used=0;
        for(U i=0;i<4;++i){
            const Wide track=table+word(table+8+i*8);
            const Wide mapping=track+word(track+8);
            const U level=word(track),n=word(mapping),ids=word(mapping+4);
            if(word(table+4+i*8)!=0x220e || word(track+4)!=0x100 ||
               level<0x4000 || level>0x407f || !n || n>2 || cursor+n>channels)return false;
            int16_t* dst=stems.data()+cursor*frames;
            for(U j=0;j<n;++j){
                const U channel=(ids>>(j*8))&255;
                if(channel>=channels || (used&(1u<<channel)))return false;
                used|=1u<<channel;
                for(U k=0;k<frames;++k)
                    memcpy(dst+k*n+j,pcm+32+2*(channels*k+channel),2);
            }
            clip={dst,frames,hdr[1],n,hdr[3],bool(hdr[4])};
            out.notes.push_back({0,~0u,clip,volume*(level&127)/(127.f*127.f),0.f,1.f});
            cursor+=n;
        }
        if(cursor!=channels)return false;
        music=std::move(out);
        return true;
    }
};
}
