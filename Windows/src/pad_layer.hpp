// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace desktop {
struct ControlLayer {
    HWND layer{};
    HDC dc{};HBITMAP bitmap{};HGDIOBJ original{};
    BYTE* pixels{};
    int width{},height{};
    POINT last{};
    std::uint64_t items{},directions{};
    unsigned mask=~0u;bool menu=false;
    std::array<float,4> axes{};
    PadArt icons;
    ~ControlLayer(){
        if(layer)DestroyWindow(layer);
        if(original)SelectObject(dc,original);
        if(bitmap)DeleteObject(bitmap);
        if(dc)DeleteDC(dc);
    }
    bool create(HWND parent,int w,int h){
        width=w;height=h;
        BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        dc=CreateCompatibleDC(nullptr);
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        if(!bitmap||!dc)return false;
        original=SelectObject(dc,bitmap);
        layer=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",
            WS_POPUP,0,0,w,h,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        return layer!=nullptr;
    }
    void display(HWND w,TouchMap map,const int* cfg,const SlotData* data,unsigned buttons,std::array<float,4> a){
        POINT pos{};ClientToScreen(w,&pos);
        if(menu==data->menu&&items==data->items&&directions==data->directions&&mask==buttons&&a==axes&&last.x==pos.x&&last.y==pos.y)return;
        {
            Bitmap target(width,height,width*4,PixelFormat32bppPARGB,pixels);
            Graphics g(&target);g.SetSmoothingMode(SmoothingModeAntiAlias);g.Clear(Color(0u));
            icons.draw(g,map,cfg,-2,buttons,a[0],a[1],a[2],a[3],data);
        }
        SIZE sz{width,height};POINT origin{};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(UpdateLayeredWindow(layer,nullptr,&pos,&sz,dc,&origin,0,&blend,ULW_ALPHA)){
            if(!IsWindowVisible(layer))ShowWindow(layer,SW_SHOWNOACTIVATE);
            menu=data->menu;items=data->items;directions=data->directions;mask=buttons;axes=a;last=pos;
        }
    }
};
extern "C" __declspec(dllexport) void displayControls(HWND parent,const TouchMap* map,const int* cfg,const SlotData* data,
                                                     unsigned mask,float sx,float sy,float ax,float ay){
    static std::unique_ptr<ControlLayer> layer;
    if(!map||!parent||!cfg){layer.reset();return;}
    if(!layer||map->width!=layer->width||map->height!=layer->height){
        layer=std::make_unique<ControlLayer>();
        if(!layer->create(parent,map->width,map->height)){layer.reset();return;}
    }
    layer->display(parent,*map,cfg,data,mask,{sx,sy,ax,ay});
}
}
