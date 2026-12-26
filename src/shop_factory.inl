// A preset belongs to a kit. A saved list of the player's parts is only an undo source.
namespace factory {
using Parts=std::vector<uint32_t>;
struct State {
    Vehicle v{};
    uint64_t model=0;
    uint32_t kit=0,preset=0;
    Parts parts;
    bool sameVehicle(Vehicle other)const{
        return v==other&&game::exists(v)&&model==uint64_t(game::modelOf(v));
    }
};
bool read(Vehicle v,State& s){
    vmods::Info info;
    if(!game::exists(v)||!vmods::inspect(v,&info)||!apiParts())return false;
    s.v=v;s.model=game::modelOf(v);s.kit=vmods::kit(info);s.preset=vmods::preset(info);
    return s.kit&&allParts(v,&s.parts)&&!s.parts.empty();
}
bool equal(Parts a,Parts b){
    std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());return a==b;
}
bool safe(uint32_t id){return id&&!vpresets::bodyless(id);}
bool contains(const Parts& ids,uint32_t id){return std::find(ids.begin(),ids.end(),id)!=ids.end();}
enum Stage { Idle,Bridge,Apply,UndoPreset,UndoParts };
struct Job {
    Stage stage=Idle;
    State before,after;
    uint32_t target=0,want=0;
    bool available=false,rollback=false;
    double check=0,deadline=0;
    Parts observed;
} job;
int page=-1;
void invalidate(){
    forgetCar();g_car=Car{};smartsuite::clearSmartCache();rework::clearColourCache();rework::invalidateLiveRating();
    forgetUndoForStock(job.before.v);
}
void finish(const char* msg){
    util::log("factory: stage=%d target=%08X %s",int(job.stage),job.target,msg);
    job.stage=Idle;invalidate();util::notify("%s",msg);
    if(ui::isOpen()&&ui::currentMenu()==page)ui::refresh();
}
void waitStage(Stage stage){
    job.stage=stage;job.observed.clear();job.check=util::now()+0.15;job.deadline=util::now()+2.5;
}
bool apply(Stage stage,uint32_t id){
    if(!safe(id)||!job.before.sameVehicle(job.before.v))return false;
    if(stage!=UndoPreset&&job.before.v!=game::vehicle())return false;
    if(!vpresets::apply(job.before.v,id))return false;
    job.want=id;waitStage(stage);invalidate();
    util::log("factory: submitted stage=%d kit=%08X preset=%08X",int(stage),job.before.kit,id);
    return true;
}
void restoreParts(const State& now){
    const auto& old=job.before;
    if(!old.sameVehicle(now.v)||now.kit!=old.kit)return finish("套件已变化，停止写入，保留撤销记录。");
    // Only remove extras. Replace structural items in place, never strip wheels.
    for(auto id:now.parts)if(!contains(old.parts,id)){
        auto slot=partSlot(id);
        if(riskySlot(slot)||slot==kRimsSlot||slot==0x63E56DDFu)continue;
        bool replace=false;
        for(auto prior:old.parts)if(slot&&partSlot(prior)==slot){replace=true;break;}
        if(!replace)api().remove(now.v,id);
    }
    Parts current;
    if(!allParts(now.v,&current))return finish("无法核对当前零件，撤销记录已保留。");
    for(auto id:old.parts)if(!contains(current,id))api().add(now.v,id);
    waitStage(UndoParts);invalidate();
}
void undo(bool rollback){
    State now;
    if(job.stage!=Idle&&!rollback)return util::notify("%s","正在核对原厂配置。");
    if(!job.available||!job.before.sameVehicle(rollback?job.before.v:game::vehicle())||!read(job.before.v,now))
        return finish("当前车辆无法读取，未执行撤销。");
    if(now.kit!=job.before.kit)return finish("套件已变化，停止撤销。");
    job.rollback=rollback;
    if(safe(job.before.preset)&&now.preset!=job.before.preset&&contains(vpresets::possible(now.v),job.before.preset)){
        if(apply(UndoPreset,job.before.preset))return;
    }
    restoreParts(now);
}
void start(State base,uint32_t target){
    State now;
    if(job.stage!=Idle||!base.sameVehicle(game::vehicle())||stillFitting(base.v)||!read(base.v,now)||
       now.kit!=base.kit||now.preset!=base.preset||!equal(now.parts,base.parts))
        return util::notify("%s","车辆配置变化，请重新进入原厂页。");
    auto choices=vpresets::possible(now.v);
    if(!safe(target)||!contains(choices,target))return util::notify("%s","该版本不可安全套用。");
    uint32_t bridge=0;
    if(now.preset==target){
        for(auto id:choices)if(safe(id)&&id!=target){bridge=id;break;}
        if(!bridge)return util::notify("%s","游戏会忽略同一预设，本车没有安全的过渡版本，已保留现状。");
    }
    Job previous=job;
    job={};job.before=now;job.target=target;job.available=true;
    if(!apply(bridge?Bridge:Apply,bridge?bridge:target)){
        job=std::move(previous);return util::notify("%s","游戏未接受预设调用。");
    }
    util::notify("%s","正在恢复原厂，请留在车内直到核对完成。");
}
void tick(double now){
    if(job.stage==Idle||now<job.check)return;
    job.check=now+0.12;
    if(!job.before.sameVehicle(job.before.v))return finish("原车辆已失效，恢复中止。");
    State s;
    if(!read(job.before.v,s)){
        if(now>=job.deadline)finish("车辆信息读取超时，已保留撤销。");
        return;
    }
    if(s.kit!=job.before.kit)return finish("车辆套件变化，已停止恢复。");
    if((job.stage==Bridge||job.stage==Apply)&&job.before.v!=game::vehicle()){
        undo(true);return;
    }
    if(job.stage==UndoParts){
        if(equal(s.parts,job.before.parts)){
            const bool exact=s.preset==job.before.preset;
            job.available=false;
            return finish(!exact?"改装前的零件已恢复，预设编号未还原。":job.rollback?"原厂预设未生效，已回退原配置。":"已撤销恢复原厂，改装前的零件已核对。");
        }
        if(now>=job.deadline)finish("部分零件尚未还原，保留撤销记录，可重试。");
        return;
    }
    if(s.preset==job.want&&equal(job.observed,s.parts)){
        if(job.stage==Bridge){
            if(!apply(Apply,job.target))undo(true);
        }else if(job.stage==UndoPreset)restoreParts(s);
        else{
            job.after=s;
            util::log("factory: checked preset=%08X before=%zu after=%zu",s.preset,job.before.parts.size(),s.parts.size());
            finish(equal(s.parts,job.before.parts)?"游戏已切回原厂预设，零件清单无变化。":"原厂预设已生效，已保留恢复前的配置。");
        }
        return;
    }
    job.observed=s.preset==job.want?s.parts:Parts{};
    if(now>=job.deadline){
        if(job.stage==UndoPreset)restoreParts(s);
        else undo(true);
    }
}
void build(ui::Menu& m){
    State base;
    const Vehicle v=game::vehicle();
    if(job.stage!=Idle){m.info("正在核对","请稍候，保留当前车辆。");return;}
    if(!game::exists(v)||!vpresets::supported()||!read(v,base)){
        m.info("无法读取原厂配置","请坐进支持原生预设且能读取配件的车辆。");return;
    }
    const auto ids=vpresets::possible(v);
    const auto known=safe(base.preset)&&contains(ids,base.preset);
    if(known)m.action("恢复本车原厂预设","使用游戏记录的最后一个原生版本。清除额外改装，保留恢复前的配置供撤销。",[base]{start(base,base.preset);});
    else m.info("原版本未知","无法确定最初的版本，请从同套件原厂预设中选择。");
    if(job.available&&job.before.sameVehicle(v))m.action("撤销恢复原厂","回到上次恢复前的整车零件，会覆盖之后的改装。",[v]{
        if(game::vehicle()==v&&!stillFitting(v))undo(false);
    });
    for(size_t i=0;i<ids.size();++i){
        const auto id=ids[i];if(!safe(id)||(known&&base.preset==id))continue;
        m.action(util::fmt("原厂版本 %zu / %zu",i+1,ids.size()),"切换到本车同套件的另一个原生版本。可能改变配色、内饰与涂装，可撤销。",[base,id]{start(base,id);});
    }
    if(ids.empty())m.info("没有原生预设","不会用历史改装记录替代原厂配置。");
}
}
bool factoryBusy(const Vehicle& v){return factory::job.stage!=factory::Idle&&factory::job.before.v==v;}
