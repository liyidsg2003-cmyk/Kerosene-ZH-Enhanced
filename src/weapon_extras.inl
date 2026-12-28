// Menyoo DX12 v4.3.2 (MIT, docs/Menyoo-LICENSE.txt), offline 1.0.2.1.
// Re-resolve catalog entries by hash before every edit and restoration.
namespace extras {
bool hide=false,drive=false,pending=false;
int filter=0;
Ped hidden{};
double next=0;
unsigned generation=0;
struct Guns {uint32_t hashes[64]{};int n=0;};
#if defined(_MSC_VER) && defined(_WIN32)
using A=uintptr_t;
using U=uint32_t;
bool valid(A a){return a>=0x10000 && a<0x7fffffff0000ull;}
template<class T>T& at(A a){return *reinterpret_cast<T*>(a);}
A base(){
    if(getGameVersion()!=KEROSENE_GAME_BUILD)return 0;
    A b=A(getGameBase());
    if(!b || memcmp((void*)(b+0x11ffe60),"\x48\x83\xec\x28\xe8\x27\x19\xe8\xfe",9) ||
       memcmp((void*)(b+0x81790),"\x41\x57\x41\x56\x41\x54\x56\x57",8))return 0;
    return b;
}
void stored(Guns* out,Vehicle v,U primary){
    __try{
        A b=base();
        if(!b || memcmp((void*)(b+0xb44d50),"\x56\x57\x53\x48\x83\xec\x20\x48",8) ||
            memcmp((void*)(b+0x20a0d30),"\x48\x83\xec\x38\x48\x8b\x01\x48",8) ||
            memcmp((void*)(b+0x1036c0),"\x56\x57\x53\x48\x83\xec\x20\x89",8))return;
        auto mgr=at<A>(b+0xa922bd8);
        if(!valid(mgr))return;
        alignas(16) uint64_t ref[]={v.a,v.b};
        U ids[2]={v.valid()?reinterpret_cast<U(*)(const uint64_t*)>(b+0x20a0d30)(ref):0,
            primary && primary!=UINT32_MAX?reinterpret_cast<U(*)(U)>(b+0x1036c0)(primary):0};
        for(U id:ids){
            if(!id || id==primary || id==UINT32_MAX)continue;
            A inv=reinterpret_cast<A(*)(A,U)>(b+0xb44d50)(mgr,id);
            if(!valid(inv))continue;
            A inner=at<A>(inv+0x10);
            if(!valid(inner))continue;
            U count=at<U>(inner+0x60);
            A table=at<A>(inner+0x68);
            if(count>4096 || !valid(table))continue;
            for(U g=0;g<count;g++){
                A group=table+g*0x190;
                for(int i=0;i<16;++i){
                    if(at<uint8_t>(group+i)&128)continue;
                    A item=at<A>(group+0x20+i*0x18);
                    if(!valid(item))continue;
                    A meta=at<A>(item+0x38);
                    if(!valid(meta))continue;
                    U hash=at<U>(meta+0x20);
                    if(!hash || hash==0xa2719263 || !valid(reinterpret_cast<A(*)(U)>(b+0x11ffe60)(hash)))continue;
                    if(std::find(out->hashes,out->hashes+out->n,hash)==out->hashes+out->n)
                        out->hashes[out->n++]=hash;
                    if(out->n==64)return;
                }
            }
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){out->n=0;}
}
struct Catalog {
    A item,holder,info;
    bool resolve(A b,U hash){
        if(!hash || hash==0xa2719263)return false;
        item=reinterpret_cast<A(*)(U)>(b+0x81790)(hash);
        holder=reinterpret_cast<A(*)(U)>(b+0x11ffe60)(hash);
        if(!valid(item) || !valid(holder) || at<A>(item+0x28)!=holder || at<U>(item+0x20)!=hash)return false;
        info=at<A>(holder+0x10);
        return valid(info);
    }
};
struct Drive {
    U hash,old[9],changed[9];
    A identity;
    bool update(A b,U key,bool on){
        Catalog c{};
        if(!c.resolve(b,key))return false;
        U* f=&at<U>(c.info+0x348);
        U* words[]={f,f+1,f+2,f+3,f+4,&at<U>(c.item+0x74),&at<U>(c.item+0x80),&at<U>(c.info+0x30),&at<U>(c.info+0x34)};
        if(on){
            if(!(f[0]&16) || (f[0]&(1u<<23)))return false;
            for(int i=0;i<9;i++)old[i]=changed[i]=*words[i];
            changed[0]=(old[0]|(1u<<6)|(1u<<26))&~(1u<<10);
            changed[1]=(old[1]|128)&~((1u<<10)|(1u<<28));
            changed[2]=(old[2]|(1u<<14))&~(1u<<12);
            changed[3]&=~((1u<<17)|1);changed[4]&=~1u;
            changed[5]|=1u<<26;changed[6]&=~1u;
            if(old[7]==3){changed[7]=2;changed[8]=0xfae7f0d5;}
            hash=key;identity=c.info;
        }
        if(c.info!=identity)return false;
        for(int i=0;i<9;i++)if(old[i]!=changed[i]){
            if(on)*words[i]=changed[i];
            else if(*words[i]==changed[i])*words[i]=old[i];
        }
        return true;
    }
} driving[64]{};
int num=0;
struct Damage{A address;float old;} damage[32]{};
int saved=0;
U active=0;
void rounds(A b,U key){
    if(key==active)return;
    Catalog c{};
    for(int pass=0;pass<2;pass++){
        U hash=pass?key:active;
        if(!c.resolve(b,hash)){
            if(!pass && saved)return;
            if(pass){active=0;return;}
            continue;
        }
        A modes=at<A>(c.holder+0x110);
        auto n=at<uint16_t>(c.holder+0x118);
        if(!n || n>32 || !valid(modes))return;
        if(pass){saved=0;active=key;}
        for(int i=0;i<n;i++){
            A m=at<A>(modes+8*i);
            if(!valid(m))continue;
            A data=at<A>(m+0x10);
            if(!valid(data))continue;
            auto& d=at<float>(data+0x18);
            if(pass && d>1 && d<=100000){
                damage[saved++]={data,d};
                d=1;
            }
            if(!pass)for(int j=0;j<saved;j++)if(data==damage[j].address){
                if(d==1)d=damage[j].old;
                damage[j]=damage[--saved];
                break;
            }
        }
        if(!pass && saved)return;
        if(!pass)active=0;
    }
    active=key;
}
struct Limits{bool on;U head,limb;uint8_t disabled;} limits{};
void threshold(A b,int mode,U hash){
    Catalog c{};
    if(mode==2){
        if(!c.resolve(b,hash))mode=0;
        else switch(at<U>(c.info+0x2c)){
        case 0:case 0x18d5fa97:case 0xbe5b8969:case 0x29268262:case 0xc6e9a5c5:case 0xd49321d4:case 0xa00fc1e4:mode=0;break;
        }
    }
    if(!mode && !limits.on)return;
    auto& h=at<U>(b+0x77b1670);auto& l=at<U>(b+0x77b1678);auto& d=at<uint8_t>(b+0x875a000);
    if(!limits.on)limits={true,h,l,d};
    h=mode?(mode==3?999999:1):limits.head;
    l=mode?1:limits.limb;
    d=mode?0:limits.disabled;
    limits.on=mode!=0;
}
bool change(bool car,const U* keys,int count,U held,bool tranq,int mode){
    __try{
        A b=base();if(!b)return false;
        rounds(b,tranq?held:0);
        threshold(b,mode,held);
        if(!car){
            for(int i=num-1;i>=0;--i){
                auto& s=driving[i];
                if(s.update(b,s.hash,false))s=driving[--num];
            }
        }else for(int i=0;i<count && num<64;i++){
            int j=0;while(j<num && driving[j].hash!=keys[i])j++;
            if(j==num && driving[num].update(b,keys[i],true))num++;
        }
        pending=num || saved>0 || limits.on;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
void stored(Guns*,Vehicle,uint32_t){}
bool change(bool,const uint32_t*,int,uint32_t,bool,int){return false;}
#endif
void pull(){
    auto p=game::me();auto v=game::vehicle();
    if(!game::exists(v))v=PLAYER::GET_PLAYERS_LAST_VEHICLE();
    if(!game::exists(p) || !game::exists(v))return util::notify("No available vehicle found.");
    unsigned epoch=generation;
    jobs::post(i18n::tr("Retrieve Trunk Weapons").c_str(),[=]{
        if(epoch!=generation || p!=game::me() || !game::exists(p) || !game::exists(v))return;
        Guns guns;
        stored(&guns,v,uint32_t(wardrobe::inventoryOf(p)));
        int count=0;uint32_t first=0;
        for(int i=0;i<guns.n;i++){
            if(epoch!=generation || p!=game::me() || !game::exists(p))return;
            auto h=guns.hashes[i];
            if(std::none_of(g_all.begin(),g_all.end(),[=](const Weapon& w){return w.hash==h;}))continue;
            if(carried(p,h) || giveFor(p,h,false,false)==Given::Yes){if(!first)first=h;count++;}
        }
        if(first && epoch==generation && p==game::me() && game::exists(p))equip(p,first);
        util::notify("Trunk weapons available: %d",count);
    });
}
void visible(Ped p,bool show){
    if(game::exists(p) && game::nativeOk(0xA3F368F3981DE533ull))
        for(int i=7;i<=10;i++)WEAPON::_SET_PED_WEAPON_ATTACH_POINT_VISIBILITY(p,i,show);
}
void update(double now){
    auto p=game::me();
    if(hidden.valid() && (hidden!=p || !hide)){visible(hidden,true);hidden={};}
    if(now<next && now>0)return;
    next=now+.12;
    if(hide && game::exists(p)){visible(p,false);hidden=p;}
    bool car=drive && game::exists(p) && game::exists(game::vehicle());
    if(!pending && !car && !filter && g_impact!=6)return;
    std::vector<uint32_t> list;
    if(car)list=carriedList(p);
    auto held=game::exists(p)?inHand(p):0;
    pending=car || filter || g_impact==6;
    bool requested=pending;
    if(!change(car,list.data(),int(list.size()),held,g_impact==6,filter)){
        if(requested)util::notify("Weapon controls unavailable on this build.");
        filter=0;drive=false;if(g_impact==6)g_impact=0;
        pending=true;
    }
}
void clear(){
    ++generation;
    filter=0;hide=drive=false;
    if(g_impact==6)g_impact=0;
    next=0;
    pending=true;
    update(0);
}
}
