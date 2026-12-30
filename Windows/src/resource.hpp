// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace desktop {
using namespace Gdiplus;
struct Artwork {
    IStream* stream{};
    std::unique_ptr<Bitmap> image;
    explicit Artwork(int id=202){
        auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        if(!res)return;
        auto bytes=SizeofResource(nullptr,res);
        auto data=LockResource(LoadResource(nullptr,res));
        if(!data||!bytes||CreateStreamOnHGlobal(nullptr,TRUE,&stream)!=S_OK)return;
        if(FAILED(stream->Write(data,bytes,nullptr)))return;
        LARGE_INTEGER zero{};stream->Seek(zero,STREAM_SEEK_SET,nullptr);
        image.reset(Bitmap::FromStream(stream));
        if(!image||image->GetLastStatus()!=Ok)image.reset();
    }
    ~Artwork(){image.reset();if(stream)stream->Release();}
};
}
