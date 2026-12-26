#pragma once
#include <cstdint>
#include <string>
namespace shufflelook {
enum Mode { Paint=1, Stance=2, Rim=3, Style=4, Accessories=5, Everything=6, Stripes=7, Colours=8, Finish=9 };
// Body paint only: primary, secondary, alternate secondary, third, fourth and fifth paint.
// Rim livery and interior colour are not body paint.
inline bool bodyColour(uint32_t s){
    switch(s){
    case 0xFDB508CBu: case 0x96853611u: case 0x32A87BF6u: case 0x5A3D8325u:
    case 0xE2A9482Fu: case 0xCA4430C4u: return true;
    }
    return false;
}
inline bool layerSlot(uint32_t s){return s==0x805D8F10u||s==0x46268FEEu;}
// A part's compare row may have an empty slot (the table was decoded without it). An empty slot is
// "unknown", never a conflict; a non-zero slot that differs, or the game's own slot native that
// differs, is an explicit conflict.
inline bool slotAcceptable(uint32_t listedSlot,uint32_t compareSlot,uint32_t nativeSlot){
    if(compareSlot&&compareSlot!=listedSlot)return false;
    if(nativeSlot&&nativeSlot!=listedSlot)return false;
    return true;
}
inline bool contains(const std::string& s,const char* what){return s.find(what)!=std::string::npos;}
// 0 other, 1 stripe, 2 twin (two-line) stripe. raw: English name; shown: localized name.
inline int stripeClass(const std::string& raw,const std::string& shown){
    bool stripe=contains(raw,"stripe")||contains(raw,"pinstrip")||contains(raw,"条纹")||contains(shown,"条纹");
    if(!stripe)return 0;
    bool twin=contains(raw,"twin stripe")||contains(raw,"twin-stripe")||contains(raw,"twinstripe")||
        contains(raw,"dual stripe")||contains(raw,"double stripe")||
        contains(shown,"双条纹")||contains(shown,"双重条纹")||contains(shown,"双线");
    if(!twin&&contains(shown,"条纹")&&(contains(shown,"Twin")||contains(shown,"twin")||contains(shown,"Dual")||contains(shown,"dual")))
        twin=true;
    return twin?2:1;
}
// The known sticker/decal slots (same set as paintclean::decal); Paint & Wraps also holds colour
// companion slots and livery layers, which are not stickers.
inline bool stickerSlot(uint32_t slot){
    switch(slot){
    case 0xCA4AD6F8u:case 0x22C10B34u:case 0xD1588A4Au:case 0x2B768E01u:
    case 0xA8729566u:case 0xB341236Fu:case 0xAE6293FDu:case 0x574AC2CDu:
    case 0x9128A436u:case 0x12E67559u:case 0x9D8534A4u:case 0x90F3C780u:
    case 0x24976C6Bu:case 0x97B2584Cu:case 0x655AFDAEu:case 0x573F2FF0u:
    case 0x0E13A5CBu:case 0x6C5A65DFu:case 0x87367F06u:case 0x6AE72F96u:
    case 0x39352203u:case 0xFA976E8Fu:case 0x32E44EFBu:return true;
    default:return false;
    }
}
struct Budget {
    int layers,decals,body,lights,inside;
    bool take(uint32_t s,int group,bool colour){
        if(colour||s==0x1B060A0Cu||s==0x69916BD7u)return true;
        if(layerSlot(s))return layers-->0;
        if(group==3)return decals-->0;
        if(group==1)return body-->0;
        if(group==4)return lights-->0;
        if(group==5||group==7)return inside-->0;
        return false;
    }
};
inline Budget budget(int mode,int layerRoll,int decalRoll,int bodyRoll){
    return {mode==Stripes?1:(layerRoll<15?0:layerRoll<90?1:2),
            decalRoll<55?0:decalRoll<93?1:2,2+bodyRoll%4,1,1};
}
// Paint companion / effect slots (reflection colours and finish children). They follow the
// paint they belong to and are never random "stickers".
inline bool paintEffect(uint32_t slot){
    switch(slot){
    case 0xACE68306u:case 0x7F520968u:case 0x05271C29u:case 0x68DBE4F2u:case 0x69D2023Bu:
    case 0xC22B0BD3u:case 0x1FD596CBu:case 0xDD9E4400u:return true;
    }
    return false;
}
// Reflection/effect companions follow their body paint and are never random "stickers".
inline bool accepts(int mode,uint32_t slot,int group,bool colour){
    const bool material=slot==0x1B060A0Cu;
    const bool layer=layerSlot(slot);
    const bool decal=stickerSlot(slot)||(group==3&&!colour&&!material&&!layer&&!paintEffect(slot));
    if(mode==Stripes)return layer;
    if(mode==Colours)return bodyColour(slot);
    if(mode==Finish)return material||bodyColour(slot);
    if(mode==Paint||mode==Everything){
        if(colour||material||layer||decal||slot==0x69916BD7u)return true;
    }
    if(mode!=Accessories&&mode!=Everything)return false;
    switch(slot){
    case 0xA657751Cu: case 0xE03DFE17u: case 0x63E56DDFu: // chassis, suspension, structural body
    case 0x4C41A65Eu: case 0xFB653F49u: case 0xA622A940u: // steering, engine layout, plate text
    case 0x8D608FF1u: case 0xD450D996u: case 0xBF7DCC43u: return false;
    }
    return group==1||group==4||group==5||group==7;
}
}
