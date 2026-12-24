namespace live {
using namespace smartsuite;
using List=std::vector<Change>;
using Values=std::map<uint32_t,int64_t>;
struct Trial{
    Vehicle v{};int64_t model=0;
    Values before,after;
    std::string key,title;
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
        if(got==t.after.at(a.first))write(t.v,a.first,got,a.second);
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
            if(it->pass==0&&got==expected&&!hasPending(t.v))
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
    bool current()const{return game::exists(v)&&v==game::vehicle()&&int64_t(game::modelOf(v))==model;}
    bool preview(bool manual)const{
        if(!current()||!apiParts()||hasPending(v)||checking(v))return false;
        if(trial.key==key){
            if(matches(trial))return true;
            cancel();return false;
        }
        if(!cancel())return false;
        auto list=make();
        if(list.empty()||lockFilter(list).size()!=list.size()){
            if(manual)util::notify("%s","未找到匹配的配件，或此部位已锁定。");
            return false;
        }
        Trial t{v,model,{},{},key,title};
        forgetNowParts();
        for(auto& c:list){
            if(!c.item||!listedFor(v,c.slot,c.item)||!fitsModel(v,c.item)||c.slot==0x975AC445u||c.slot==0xBCBDA116u)return false;
            auto old=readSlot(v,c.slot);
            if(old<0)return false;
            if(c.slot==shopkit::finish&&shopkit::material(c.item,smart::dataOf)){
                if(list.size()!=1||old!=0||g_locks.paint)return false;
                // Apply the actual three material parts, so no synthetic parent
                // enters the trial baseline, history, verification or undo.
                for(auto child:smart::dataOf(c.item)->children){
                    auto before=readSlot(v,child.first);
                    if(before<0)return false;
                    t.before[child.first]=before;t.after[child.first]=child.second;
                }
            }else{t.before[c.slot]=old;t.after[c.slot]=c.item;}
        }
        if(t.before==t.after)return false;
        snapStock(v);
        for(auto& a:t.after)if(!write(v,a.first,t.before.at(a.first),a.second)){
            restore(t);util::notify("%s","试装未成功，已尝试恢复。");return false;
        }
        trial=std::move(t);return true;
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
        util::notify("%s","已确认。再按 A 恢复上次配置。");
    }
};
Pick pick(Vehicle v,std::string key,std::string title,std::function<List()> f){
    return {v,int64_t(game::modelOf(v)),key,title,f};
}
const Pick* action(const ui::Item* row){
    if(!row)return nullptr;
    if(auto* p=row->fn.target<Pick>())return p;
    return row->enter.target<Pick>();
}
void tick(double now){
    checkBack(now);
    selectCar(game::vehicle());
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
