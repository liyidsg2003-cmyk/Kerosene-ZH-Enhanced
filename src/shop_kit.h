#pragma once
namespace shopkit {
// A virtual kit can be consumed at install time. A zero parent by itself
// proves nothing. Require the complete, unambiguous set of installed parts.
template<class Lookup,class Read>
bool installed(uint32_t slot,uint32_t id,int64_t parent,Lookup lookup,Read read){
    if(!id || parent!=0)return false;
    auto p=lookup(id);
    if(!p||p->slot!=slot||p->children.empty())return false;
    std::set<uint32_t> seen;
    for(auto c:p->children){
        if(!c.first||!c.second||c.first==slot||!seen.insert(c.first).second)return false;
        auto child=lookup(c.second);
        if(!child||child->slot!=c.first||read(c.first)!=int64_t(c.second))return false;
    }
    return true;
}
constexpr uint32_t finish=0x1B060A0Cu;
template<class Lookup>
bool material(uint32_t id,Lookup lookup){
    auto p=lookup(id);
    if(!p||p->slot!=finish||p->children.size()!=3)return false;
    std::set<uint32_t> expected={0xC22B0BD3u,0x1FD596CBu,0xDD9E4400u};
    for(auto c:p->children){
        auto d=lookup(c.second);
        if(!expected.erase(c.first)||!d||d->slot!=c.first||!d->children.empty())return false;
    }
    return expected.empty();
}
}
