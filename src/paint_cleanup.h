#pragma once
namespace paintclean {
enum Kind { First, Second, Layers, Stripes, Stickers, Art, Pearl, Material, Effects, Original, FlipOnly, PearlOnly };
// All flip variants, including glitter, return to the plain Gloss finish.
constexpr uint32_t gloss=0x7B31961Fu;
constexpr uint32_t pearlFinish=0xDF0ECBE5u;
constexpr uint32_t knownFinishes[]={0x0A79A368u,0x345D8DC9u,0xBF6AF134u,0x8B847804u,0x5B2415C6u,pearlFinish};
inline bool isFlip(uint32_t id){
    for(auto known:knownFinishes)if(known==id)return id!=pearlFinish;
    return false;
}
// An expanded material has three component slots. Refuse mixed or stale sets.
template<class Lookup,class Read,class List>
bool detach(Kind k,uint32_t id,Lookup lookup,Read read,List& out){
    if(k==FlipOnly?!isFlip(id):k!=PearlOnly||id!=pearlFinish)return false;
    if(!shopkit::material(id,lookup))return false;
    const bool plain=k==FlipOnly;
    if(plain&&!shopkit::material(gloss,lookup))return false;
    const auto parent=read(shopkit::finish);
    if(parent==int64_t(id)){
        out.push_back({shopkit::finish,plain?gloss:0u,true,plain?"普通亮光漆":"卸下材质"});
        return true;
    }
    if(parent!=0||!shopkit::installed(shopkit::finish,id,0,lookup,read))return false;
    for(auto child:lookup(plain?gloss:id)->children)
        out.push_back({child.first,plain?child.second:0u,true,plain?"普通亮光漆":"卸下材质效果"});
    return true;
}
inline bool protect(uint32_t id,bool keepFlip,bool keepPearl){
    return (keepFlip&&isFlip(id))||(keepPearl&&id==pearlFinish);
}
constexpr uint32_t first=0x805D8F10u,second=0x46268FEEu;
inline bool decal(uint32_t slot){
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
inline bool pearl(uint32_t s){return s==0x5A3D8325u||s==0x05271C29u;}
inline bool surface(uint32_t s){
    switch(s){
    case 0xC22B0BD3u:case 0x1FD596CBu:case 0xDD9E4400u:
    case 0xACE68306u:case 0x7F520968u:case 0x68DBE4F2u:case 0x69D2023Bu:return true;
    default:return false;
    }
}
inline bool base(uint32_t s){
    return s==0xFDB508CBu||s==0x96853611u||s==0xE2A9482Fu||s==0xCA4430C4u;
}
inline bool includes(Kind k,uint32_t s,bool stripe){
    bool layer=s==first||s==second;
    switch(k){
    case FlipOnly:case PearlOnly:return false;
    case First:return s==first;
    case Second:return s==second;
    case Layers:return layer;
    case Stripes:return layer&&stripe;
    case Stickers:return decal(s);
    case Art:return layer||decal(s);
    case Pearl:return pearl(s);
    case Material:return surface(s);
    case Effects:return pearl(s)||surface(s);
    case Original:return base(s)||layer||decal(s)||pearl(s)||surface(s);
    }
    return false;
}
// A missing record is not permission to strip the car's base paint.
inline int64_t desired(Kind k,uint32_t s,int64_t current,int64_t initial){
    if(k!=Original||decal(s)||s==first||s==second)return 0;
    if(initial>0)return initial;
    return base(s)?current:0;
}
}
