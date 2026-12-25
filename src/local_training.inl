bool validRecord(const Record& r,int who) {
    if (r.character!=characters[who] || !allowed(who,Strength,r.strength) ||
        !allowed(who,Cardio,r.cardio) || r.focusLevel<0 || r.focusLevel>3 || r.focusPoints<0) return false;
    if (r.weight>=0 && r.weight<=3 && r.body>=0 && r.body<=4*highest(who,Strength)+3) return true;
    // Menyoo's gym sliders store XP in these three fields. Do not use XP as a weight or change the shape.
    auto xp=[](int x){return x==0 || x==10 || x==20 || x==25 || x==30;};
    return xp(r.body) && xp(r.weight) && xp(r.weightPoints);
}
#ifdef _WIN32
template<class T> bool external(uintptr_t a,T& value) {
    return a>0x10000 && a<0x7fff00000000ull && copyBytes(a,&value,sizeof(value));
}
// Alternate live ScriptCharacterPhysique registry, Menyoo v4.3.2. Re-walk the handle on each use.
bool strictRecord(const Record& r, int who) {
    return r.character == characters[who] && allowed(who, Strength, r.strength) && allowed(who, Cardio, r.cardio) &&
           r.weight >= 0 && r.weight <= 3 && r.body >= 0 && r.body <= 4 * highest(who, Strength) + 3 &&
           r.focusLevel >= 0 && r.focusLevel <= 3 && r.focusPoints >= 0;
}
bool registryRaw(Binding b,int who,Record& r,uintptr_t& field) {
    auto base=uintptr_t(getGameBase());
    uintptr_t mgr=0,table=0,slots=0,delegate=0,target=0,key=0;
    unsigned cap=0,handle=0,stride=0;
    const auto phys=base+0x7bc3d28;
    if (!base || b.domain>2 || !external(base+0xabc3c20+8*b.domain,mgr) || !mgr ||
        !external(phys+0x18,cap) || cap>256 || b.slot>=cap || !external(phys+0x20,table) || !table) return false;
    const auto entry=table+0x28*b.slot;
    if (!external(entry,key) || !key || !external(entry+0x1c,handle) || !handle) return false;
    const auto bucket=mgr+0x1588+64*(handle&15);
    if (!external(bucket+0x14,stride) || !stride || stride>64 || !external(bucket+8,slots) || !slots ||
        !external(slots+((handle>>4)&65535)*stride,delegate)) return false;
    delegate &= 0x00ffffffffffffffull;
    if (!delegate || !external(delegate+0x28,target) || !target || (b.target && target!=b.target) ||
        !arena.contains(target,8+sizeof(Record))) return false;
    field=target+8;
    return loadAt(field,r);
}
bool registryStrict(Binding b,int who,Record& r,uintptr_t& field) {
    auto base=uintptr_t(getGameBase());
    uintptr_t mgr=0,table=0,slots=0,delegate=0,target=0,key=0;
    unsigned cap=0,handle=0,stride=0;
    const auto phys=base+0x7bc3d28;
    if (!base || b.domain>2 || !external(base+0xabc3c20+8*b.domain,mgr) || !mgr ||
        !external(phys+0x18,cap) || cap>256 || b.slot>=cap || !external(phys+0x20,table) || !table) return false;
    const auto entry=table+0x28*b.slot;
    if (!external(entry,key) || !key || !external(entry+0x1c,handle) || !handle) return false;
    const auto bucket=mgr+0x1588+64*(handle&15);
    if (!external(bucket+0x14,stride) || !stride || stride>64 || !external(bucket+8,slots) || !slots ||
        !external(slots+((handle>>4)&65535)*stride,delegate)) return false;
    delegate &= 0x00ffffffffffffffull;
    if (!delegate || !external(delegate+0x28,target) || !target || (b.target && target!=b.target) ||
        !arena.contains(target,8+sizeof(Record))) return false;
    field=target+8;
    return loadAt(field,r) && strictRecord(r,who);
}
Binding findRegistryRaw(int who) {
    Binding result{};
    auto base=uintptr_t(getGameBase());
    unsigned cap=0;
    if (!base || !external(base+0x7bc3d40,cap) || cap>256) return {};
    for (unsigned domain:{2u,1u,0u}) for (unsigned i=0;i<cap;++i) {
        Binding b{0,i,domain,0};
        Record r; uintptr_t field;
        if (!registryRaw(b,who,r,field)) continue;
        if (result.target && result.target!=field-8) return {};
        b.target=field-8;
        result=b;
    }
    return result;
}
Binding findRegistry(int who) {
    Binding result{};
    auto base=uintptr_t(getGameBase());
    unsigned cap=0;
    if (!base || !external(base+0x7bc3d40,cap) || cap>256) return {};
    for (unsigned domain:{2u,1u,0u}) for (unsigned i=0;i<cap;++i) {
        Binding b{0,i,domain,0};
        Record r; uintptr_t field;
        if (!registryStrict(b,who,r,field)) continue;
        if (result.target && result.target!=field-8) return {};
        b.target=field-8;
        result=b;
    }
    return result;
}
#endif
