// Offline GTA VI 1.0.2.1. Menyoo DX12 v4.3.2 trainer.rs scan comparisons,
// docs/Menyoo-LICENSE.txt. Fixed title data only. No editable address field.
#include "kerosene.h"
#include "version.h"
#include "title_values.h"
namespace titleValues {
namespace {
struct Hit {Word slot=0,previous=0;};
struct Edit {Hit hit;Word changed=0;};
std::vector<Hit> hits;
Edit undo{};
Ped undoOwner{};
int type=0,rule=0,index=1;
Word target=0;
unsigned revision=0;
Ped owner{};
#if defined(_MSC_VER) && defined(_WIN32)
uintptr_t title(){
    auto b=uintptr_t(getGameBase());
    if(!b || getGameVersion()!=KEROSENE_GAME_BUILD)return 0;
    __try{
        if(memcmp((void*)(b+0x494cb3),"\xe8\x08\x4d\xe1\x04\x66\x89\x35",8))return 0;
        return b;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool dataPage(uintptr_t p){
    MEMORY_BASIC_INFORMATION info{};
    return VirtualQuery((void*)p,&info,sizeof(info))==sizeof(info) && info.State==MEM_COMMIT &&
        (info.Protect==PAGE_READWRITE || info.Protect==PAGE_WRITECOPY);
}
bool readSlot(uintptr_t b,Word slot,Word& out){
    if(!b || !allowed(slot) || !dataPage(b+slot))return false;
    __try{out=*reinterpret_cast<volatile Word*>(b+slot);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
size_t page(uintptr_t b,Word r,Hit* out,size_t room){
    if(!b || !allowed(r) || r%4096 || !dataPage(b+r))return 0;
    size_t n=0;
    __try{
        for(Word j=0;j<4096 && n<room;j+=4){
            Word bits=*reinterpret_cast<volatile Word*>(b+r+j);
            if(match(0,type==1,0,bits,target))out[n++]={r+j,bits};
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
    return n;
}
bool exchange(Hit h,Word next){
    auto b=title();
    Word prior=0;
    if(!readSlot(b,h.slot,prior) || prior!=h.previous || prior==next)return false;
    // Best effort only. Adjacent numeric fields are not proof of a scalar type.
    __try{
        auto pair=*reinterpret_cast<volatile uintptr_t*>(b+(h.slot&~7u));
        if(!reversiblePair(pair,h.slot,next))return false;
        auto p=reinterpret_cast<volatile LONG*>(b+h.slot);
        return Word(InterlockedCompareExchange(p,LONG(next),LONG(prior)))==prior;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#else
uintptr_t title(){return 0;}
bool readSlot(uintptr_t,Word,Word&){return false;}
size_t page(uintptr_t,Word,Hit*,size_t){return 0;}
bool exchange(Hit,Word){return false;}
#endif
Hit* selected(){return index>0 && size_t(index)<=hits.size()?&hits[index-1]:nullptr;}
void clear(){++revision;hits.clear();index=1;owner={};}
void scan(bool refine){
    auto b=title();auto p=game::me();
    if(!b || !game::exists(p) || (refine && (p!=owner || hits.empty())))return util::notify("Start a new game value scan first.");
    if(!refine){
        clear();owner=p;
        Hit found[limit]{};
        size_t n=0;
        for(Word r=start;r<end && n<limit;r+=4096)n+=page(b,r,found+n,limit-n);
        hits.assign(found,found+n);
    }else{
        hits.erase(std::remove_if(hits.begin(),hits.end(),[=](Hit& h){
            Word current;
            if(!readSlot(b,h.slot,current) || !match(rule,type==1,h.previous,current,target))return true;
            h.previous=current;return false;
        }),hits.end());
    }
    ++revision;index=1;
    util::notify("Game value matches: %d (limit 256)",int(hits.size()));
}
std::string format(Word n){return type?util::fmt("%.9g",value(n,true)):util::fmt("%d",int32_t(n));}
void edit(){
    auto h=selected();
    if(!h || game::me()!=owner || !game::exists(owner))return util::notify("Start a new game value scan first.");
    const Hit picked=*h;const auto rev=revision;
    const auto replacement=target;
    if(picked.previous==replacement)return util::notify("Choose a different target value.");
    ui::textInput(i18n::tr("Type YES to change this game value. Risk of crash or save damage."),"",[=](const std::string& text){
        if(text!="YES")return;
        auto cur=selected();
        if(!cur || target!=replacement || rev!=revision || cur->slot!=picked.slot || cur->previous!=picked.previous ||
           game::me()!=owner || !game::exists(owner) || !exchange(picked,replacement))
            return util::notify("Game value changed or protected. No write.");
        undoOwner=owner;undo={picked,replacement};cur->previous=replacement;
        Word read=0;
        if(readSlot(title(),picked.slot,read) && read==replacement)util::notify("Game value verified.");
        else util::notify("Could not verify game value.");
    });
}
}
void reset(){clear();target=0;type=rule=0;}
int menu(){
    int id=ui::create("Game Value Scanner","game_values");
    ui::get(id)
        .info("Experimental","Editing an unknown value may crash the game or damage saves. Save first.")
        .list("Value Type",&type,{"32-bit Integer","32-bit Float"},"Changing type clears previous results.",[]{clear();target=0;}).noSave()
        .action("Target Value","Used for the initial scan, exact comparison and confirmed edits.",[]{
            auto t=type;
            ui::textInput(i18n::tr("Target Value"),format(target),[t](const std::string& s){
                if(t!=type || !encode(s,type==1,target))util::notify("Invalid stat value.");
            });
        }).val([]{return format(target);})
        .action("First Scan","Search up to 48 MiB of writable game data. Keep up to 256 matches.",[]{scan(false);})
        .list("Next Comparison",&rule,{"Equal","Changed","Unchanged","Increased","Decreased"},"Changes are measured since your last scan.").noSave()
        .action("Refine Results","Keep only previous results matching this comparison.",[]{scan(true);})
        .integer("Result Number",&index,1,int(limit),1,"%d","Select a row from the scan.").noSave()
        .info("Game Value","Selected result and its last scanned value.",[]{
            auto h=selected();return h?util::fmt("%d/%d +%08X  %s",index,int(hits.size()),h->slot,format(h->previous).c_str()):util::fmt("— / %d",int(hits.size()));
        })
        .action("Write Target Value","Editing an unknown value may crash the game or damage saves. Save first.",edit)
        .action("Undo Last Value Edit","Restore only if the edited value has not changed.",[]{
            if(!undo.hit.slot || !game::exists(undoOwner) || game::me()!=undoOwner || !exchange({undo.hit.slot,undo.changed},undo.hit.previous))return util::notify("Game value changed or protected. No write.");
            undo={};clear();util::notify("Restored previous value.");
        })
        .action("Clear Scan Results","Discard matches without changing game values.",clear);
    return id;
}
}
