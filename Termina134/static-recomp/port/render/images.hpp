// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <unordered_map>

namespace saria::port {
// UI atlas snapshots grow down from the end of the current pixel region.
// Pose matrices and transient textures grow up from the other end. Call
// only after the prior GPU fence so eviction cannot invalidate a live draw.
class ImageCache {
    struct Location {std::weak_ptr<const Atlas> owner;U word;};
    std::unordered_map<const Atlas*,Location> resident;
    std::vector<U> offsets,pending;
    U used{};
public:
    static constexpr U capacity=Frame::snapshotCapacity;
    void clear(){resident.clear();used=0;}
    U operator[](U slot)const{return offsets[slot];}
    // Even if every snapshot is sampled from the image this frame, the
    // transient upload can overwrite cached buffer copies from an earlier
    // frame. Forget those locations before a later storage fallback.
    bool reservePixels(Wide words,U limit=capacity){
        if(words>limit)return false;
        if(used>limit-words)clear();
        return true;
    }
    template<class Upload>
    bool place(const Frame& frame,Upload upload,U limit=capacity){
        if(!reservePixels(frame.pixels.size(),limit))return false;
        const U available=limit-U(frame.pixels.size());
        offsets.resize(frame.atlases.size());
        for(int attempt=0;attempt<2;++attempt){
            pending.clear();
            U slot=0;
            for(const auto& image:frame.atlases){
                if(!image || image->empty()){clear();return false;}
                const auto it=resident.find(image.get());
                if(it!=resident.end() && !it->second.owner.expired()){
                    offsets[slot++]=it->second.word;
                    continue;
                }
                if(image->size()>available-used || resident.size()>=4096)break;
                used+=U(image->size());
                offsets[slot]=limit-used;
                resident.insert_or_assign(image.get(),Location{image,offsets[slot]});
                pending.push_back(slot++);
            }
            if(slot==offsets.size()){
                for(U i:pending)upload(*frame.atlases[i],offsets[i]);
                return true;
            }
            clear();
        }
        return false;
    }
};
}
