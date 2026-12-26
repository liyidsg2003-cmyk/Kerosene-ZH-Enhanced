namespace live {
using namespace smartsuite;
using List=std::vector<Change>;
using Values=std::map<uint32_t,int64_t>;
struct Trial{
    Vehicle v{};int64_t model=0;
    Values before,after;
    std::string key,title;
    bool pinned()const{return key.rfind("roll/",0)==0;}
    bool valid()const{return !key.empty()&&game::exists(v)&&int64_t(game::modelOf(v))==model;}
};
Trial trial;
std::map<std::string,Trial> history;
std::string suppress,hover,queued;
double since=0;
Vehicle owner{};
int64_t ownerModel=0;
const ui::Item* slider=nullptr;
std::function<void()> resetSlider;
bool write(Vehicle v,uint32_t slot,int64_t from,int64_t to){
    if(from==to)return true;
    if(!apiParts()||from<0||to<0)return false;
    const bool ok=to?api().add(v,uint32_t(to))!=FALSE:api().remove(v,uint32_t(from))!=FALSE;
    forgetNowParts();g_cur.at=0;
    return ok;
}
struct CheckBack {Trial trial;double due;int pass;};
std::vector<CheckBack> checks;
double frameTime=0;
bool checking(Vehicle v){
    for(auto& c:checks)if(c.trial.v==v)return true;
    return false;
}
bool restore(const Trial& t){
    if(!t.valid())return false;
    forgetNowParts();
    for(auto& a:t.before){
        auto got=readSlot(t.v,a.first);
        if(got==a.second)continue;
        if(got==t.after.at(a.first)||(t.pinned()&&got==0&&a.second>0))write(t.v,a.first,got,a.second);
    }
    forgetNowParts();
    for(auto& a:t.before)if(readSlot(t.v,a.first)!=a.second){
        checks.push_back({t,frameTime+.15,0});return false;
    }
    return true;
}
void checkBack(double now){
    frameTime=now;
    for(auto it=checks.begin();it!=checks.end();){
        if(now<it->due){++it;continue;}
        auto& t=it->trial;
        if(!t.valid()){it=checks.erase(it);continue;}
        forgetNowParts();
        std::string bad;bool conflict=false;
        for(auto& kv:t.before){
            auto got=readSlot(t.v,kv.first),expected=t.after.at(kv.first);
            if(got==kv.second)continue;
            if(it->pass==0&&(got==expected||(t.pinned()&&got==0&&kv.second>0))&&!hasPending(t.v))
                write(t.v,kv.first,got,kv.second);
            if(it->pass){
                util::log("trial restore %s slot=%08X before=%08llX trial=%08llX read=%08llX",t.title.c_str(),kv.first,(unsigned long long)kv.second,(unsigned long long)expected,(unsigned long long)got);
                if(got>=0&&got!=expected)conflict=true;
            }
            bad+=(bad.empty()?"":"、")+slotName(kv.first);
        }
        if(!bad.empty()&&!it->pass){it->pass=1;it->due=now+.30;++it;continue;}
        if(!bad.empty())util::notify("%s：%s",bad.c_str(),conflict?"配置已改变，未覆盖新配件。":"未确认恢复，请检查当前配置。");
        it=checks.erase(it);
    }
}
bool cancel(){
    auto t=std::move(trial);trial={};slider=nullptr;
    if(resetSlider){resetSlider();resetSlider={};}
    return t.key.empty()||restore(t);
}
void leave(){cancel();hover.clear();suppress.clear();queued.clear();}
void selectCar(Vehicle v){
    auto model=game::exists(v)?int64_t(game::modelOf(v)):0;
    if(v!=owner||model!=ownerModel){leave();history.clear();owner=v;ownerModel=model;}
}
bool matches(const Trial& t){
    if(!t.valid())return false;
    forgetNowParts();
    for(auto& a:t.after)if(readSlot(t.v,a.first)!=a.second)return false;
    return true;
}
void verify(const Trial& t,bool undo){
    std::vector<Expected> ex;
    for(auto& a:t.before)if(a.second!=t.after.at(a.first))
        ex.push_back({a.first,uint32_t(undo?a.second:t.after.at(a.first)),undo?t.after.at(a.first):a.second});
    queueVerify(t.v,ex,undo?"恢复上次确认":t.title,undo);
}
struct Pick{
    Vehicle v;int64_t model;
    std::string key,title;
    std::function<List()> make;
    std::function<void()> onConfirm;   // optional: runs once the confirmed change is written (e.g. tank protection)
    bool current()const{return game::exists(v)&&v==game::vehicle()&&int64_t(game::modelOf(v))==model;}
    bool preview(bool manual)const{
        if(!current()||!apiParts()||hasPending(v)||checking(v))return false;
        if(trial.key==key){
            if(matches(trial))return true;
            cancel();return false;
        }
        const bool replacing=trial.pinned()&&key.rfind("roll/",0)==0;
        if(replacing){
            if(!trial.valid()||trial.v!=v||trial.model!=model)return false;
        }else if(!cancel())return false;
        auto list=make();
        if(list.empty()||lockFilter(list).size()!=list.size()){
            if(manual)util::notify("%s","未找到匹配的配件，或此部位已锁定。");
            return false;
        }
        Trial t{v,model,{},{},key,title};
        forgetNowParts();
        for(auto& c:list){
            // 0.15 local: anyPart rows (cross-kit / catalog parts) preview through ViceHook's add too.
            // item 0 is a removal trial: only when something is fitted in that slot.
            if(c.slot==0x975AC445u||c.slot==0xBCBDA116u)return false;
            if(c.item&&!c.anyPart&&(!listedFor(v,c.slot,c.item)||!fitsModel(v,c.item)))return false;
            auto old=readSlot(v,c.slot);
            if(old<0)return false;
            if(!c.item&&old==0)return false;
            if(c.item&&c.slot==shopkit::finish&&shopkit::material(c.item,smart::dataOf)&&
               !(old>0&&key.rfind("clean/",0)==0&&c.anyPart)){
                if(old!=0||g_locks.paint)return false;
                // Apply the actual three material parts, so no synthetic parent
                // enters the trial baseline, history, verification or undo.
                for(auto child:smart::dataOf(c.item)->children){
                    auto before=readSlot(v,child.first);
                    if(before<0||t.after.count(child.first))return false;
                    t.before[child.first]=before;t.after[child.first]=child.second;
                }
            }else{if(t.after.count(c.slot))return false;t.before[c.slot]=old;t.after[c.slot]=c.item;}
        }
        if(replacing){
            // The prior preview stays on the vehicle. Only return parts absent
            // from this roll, and retain the pre-page baseline for B and undo.
            Trial delta{v,model,t.before,t.after,"roll/delta",title};
            for(auto& a:trial.before){
                const auto slot=a.first;
                const auto got=readSlot(v,slot);
                if(got<0||(got!=trial.after.at(slot)&&got!=a.second&&got!=0)){
                    util::notify("%s：配置已变化，保留当前试装。",slotName(slot).c_str());return false;
                }
                delta.before[slot]=got;
                if(!delta.after.count(slot))delta.after[slot]=a.second;
                else t.before[slot]=a.second;
            }
            if(delta.before==delta.after)return false;
            // Install replacements first, then retire previous-only slots.
            for(int pass=0;pass<2;++pass)for(auto& a:delta.after){
                if((a.second==0)!=(pass==1)||delta.before.at(a.first)==a.second)continue;
                if(!write(v,a.first,delta.before.at(a.first),a.second)){
                    restore(delta);
                    util::notify("%s：切换失败，正在还原上一套。",slotName(a.first).c_str());return false;
                }
            }
            trial=std::move(t);
            return true;
        }
        if(t.before==t.after)return false;
        snapStock(v);
        for(auto& a:t.after)if(!write(v,a.first,t.before.at(a.first),a.second)){
            if(t.pinned()&&readSlot(v,a.first)==t.before.at(a.first)){
                util::log("roll: refused slot=%08X",a.first);
                continue;
            }
            restore(t);util::notify("%s：试装失败，已尝试恢复。",slotName(a.first).c_str());return false;
        }
        trial=std::move(t);return true;
    }
    // A dial changes just its own parts. Do not unfit the whole outfit on every click.
    bool adjustPage(uint32_t slot,uint32_t id)const{
        if(!current()||trial.key!=key||!trial.pinned()||!trial.valid()||hasPending(v)||checking(v))return false;
        if(!listedFor(v,slot,id)||!fitsModel(v,id)||lockFilter({{slot,id,false,""}}).empty())return false;
        Trial delta{v,model,{},{},"dial",title};
        if(slot==shopkit::finish&&shopkit::material(id,smart::dataOf)){
            if(g_locks.paint)return false;
            for(auto child:smart::dataOf(id)->children)delta.after[child.first]=child.second;
        }else delta.after[slot]=id;
        forgetNowParts();
        for(auto& a:delta.after){
            if(!trial.before.count(a.first))return false;
            auto got=readSlot(v,a.first);
            if(got<0||(got&&got!=trial.after.at(a.first)&&got!=trial.before.at(a.first)))return false;
            delta.before[a.first]=got;
        }
        for(auto& a:delta.after)if(!write(v,a.first,delta.before.at(a.first),a.second)){
            restore(delta);return false;
        }
        for(auto& a:delta.after)trial.after[a.first]=a.second;
        return true;
    }
    // Keep a page preview in place when the cursor moves. Commit the existing
    // values, never a freshly generated list or a second installation.
    bool confirmPage()const{
        if(!current()||trial.key!=key||!trial.pinned()||!trial.valid()||hasPending(v)||checking(v)){
            util::notify("%s","当前没有可确认的试装，请重新抽取。");return false;
        }
        forgetNowParts();
        auto accepted=trial;
        int skipped=0;
        for(auto& a:accepted.before){
            auto got=readSlot(v,a.first);
            if(got==accepted.after.at(a.first))continue;
            util::log("roll: slot=%08X before=%08llX wanted=%08llX got=%08llX",a.first,(unsigned long long)a.second,(unsigned long long)accepted.after.at(a.first),(unsigned long long)got);
            if(got==0&&a.second>0){
                write(v,a.first,0,a.second);got=readSlot(v,a.first);
            }
            if(got!=a.second){
                util::notify("%s：%s",slotName(a.first).c_str(),got<0?"读不到配件，暂时无法确认。":"配置发生变化，请左右重选这一项。");return false;
            }
            accepted.after[a.first]=a.second;++skipped;
        }
        if(accepted.before==accepted.after){util::notify("%s","本车未接受任何变化，请换一套。");return false;}
        if(!matches(accepted)){util::notify("%s","联动配件仍在变化，请稍后确认。");return false;}
        trial=std::move(accepted);
        commit();
        if(skipped)util::notify("保留了 %d 项未生效的原件，已确认其余试装。",skipped);
        return true;
    }
    void operator()()const{
        if(!current())return;
        selectCar(v);
        if(checking(v)){util::notify("%s","正在核对原件，请稍后确认。");return;}
        if(hasPending(v)){
            if(history.count(key)&&hover==key)queued=key;
            else util::notify("%s","正在核对，请稍后确认。");
            return;
        }
        if(trial.key!=key&&!cancel())return;
        auto it=history.find(key);
        if(trial.key.empty()&&it!=history.end()&&matches(it->second)){
            auto t=it->second;
            if(!restore(t))return;
            history.erase(it);verify(t,true);
            suppress=hover=key;
            util::notify("%s","已恢复上次确认的配置。");return;
        }
        if(!preview(true)){util::notify("%s","已是当前配置，或本车无法安全更换。");return;}
        commit();
    }
    void commit()const{
        auto t=std::move(trial);trial={};slider=nullptr;
        resetSlider={};
        Snapshot snap;snap.v=v;snap.model=model;snap.valid=snap.readable=true;snap.what=title;
        for(auto& a:t.before)if(a.second!=t.after.at(a.first)){
            rememberStock(v,a.first,a.second);
            snap.slots[a.first]=a.second;snap.appliedTo[a.first]=t.after.at(a.first);
        }
        for(auto i=history.begin();i!=history.end();){
            bool overlap=false;
            for(auto& a:t.after)if(i->second.after.count(a.first))overlap=true;
            if(overlap)i=history.erase(i);else ++i;
        }
        history[key]=t;g_undo=snap;verify(t,false);suppress=hover=key;
        if(onConfirm)onConfirm();
        util::notify("%s",t.key.rfind("clean/",0)==0?"正在核对漆面，可选择撤销上次移除。":t.pinned()?"已确认试装，正在核对。":"已确认。再按 A 恢复上次配置。");
    }
};
Pick pick(Vehicle v,std::string key,std::string title,std::function<List()> f,std::function<void()> confirmed={}){
    return {v,int64_t(game::modelOf(v)),key,title,f,std::move(confirmed)};
}
const Pick* action(const ui::Item* row){
    if(!row)return nullptr;
    if(auto* p=row->fn.target<Pick>())return p;
    return row->enter.target<Pick>();
}
void tick(double now){
    checkBack(now);
    selectCar(game::vehicle());
    if(trial.pinned())return;
    auto row=ui::liveSelected();
    if(slider&&slider==row)return;
    const auto* p=action(row);
    if(!p||!p->current()){if(!trial.key.empty()||!hover.empty())leave();return;}
    if(hover!=p->key){
        leave();hover=p->key;since=now;
    }
    if(hasPending(p->v)||checking(p->v))return;
    if(queued==hover){queued.clear();if(history.count(hover)&&matches(history.at(hover)))(*p)();return;}
    if(suppress!=hover&&now-since>=.085){
        suppress=hover;p->preview(false);
    }
}
}
