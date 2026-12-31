// SPDX-License-Identifier: GPL-2.0-or-later
// The generated table owns the options, labels, order and ranges on both platforms.
    static constexpr int Sections=int(std::size(sectionNames));
    bool expanded[OptionCount]{};
    std::vector<int> order;
    const Control& item(int key)const{
        for(const auto& c:controls)if(c.key==key)return c;
        return controls[0];
    }
    bool visible(int key)const{
        switch(key){
        case k_size:case k_gap:case k_opacity:case k_floating:case k_pad:case k_touch:
        case k_labels:case k_haptic:case k_dual:case k_screenShortcut:case k_aimMouse:return false;
        case k_mouseSpeed:return tab==1;
        default:break;
        }
        const auto& c=item(key);
        bool supported=std::find(std::begin(nativeOrder),std::end(nativeOrder),key)!=std::end(nativeOrder);
        return (supported||key==k_mouseSpeed)&&c.section==tab&&(c.owner<0||expanded[c.owner]);
    }
    void rebuild(){
        order.clear();
        for(auto key:nativeOrder)if(visible(key))order.push_back(key);
        for(const auto& c:controls)if(visible(c.key)&&std::find(order.begin(),order.end(),c.key)==order.end())
            order.push_back(c.key);
        auto first=[&](Option key){
            auto it=std::find(order.begin(),order.end(),key);
            if(it!=order.end())std::rotate(order.begin(),it,it+1);
        };
        if(tab==4){first(k_resumeHere);first(k_jump);first(k_dash);first(k_textRate);}
        if(tab==1){first(k_mouseSwap);first(k_arrowMove);first(k_mouseSpeed);}
        if(!visible(selection))selection=order.front();
    }
    void section(int index){
        tab=(index+Sections)%Sections;
        std::fill_n(expanded,OptionCount,false);
        rebuild();selection=order.front();
    }
    void reset(int key){
        for(const auto& c:controls)if(c.key==key||c.owner==key)prefs.v[c.key]=rows[c.key].base;
    }
    void change(int delta){
        auto& r=rows[selection];auto& v=prefs.v[selection];
        v=r.high==1?!v:std::clamp(v+r.step*delta,r.low,r.high);
    }
    #include "settings_window.inc.hpp"
