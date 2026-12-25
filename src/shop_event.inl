bool eventTargetGeo(Vehicle v,uint32_t slot,int field,float target,std::vector<Change>& out,std::vector<std::string>& notes,const char* label){
    if(readSlot(v,slot)<0)return false;
    uint32_t pick=0;float delta=1e5f;
    for(uint32_t id:listed(slot)){
        const auto* d=smart::dataOf(id);
        if(!d||!d->hasGeo||d->geoN<=field||!fitsModel(v,id))continue;
        float x=d->geo[field];
        if(!std::isfinite(x)||std::abs(x-target)>std::max(.08f,std::abs(target)*.9f))continue;
        if(std::abs(x-target)<delta){delta=std::abs(x-target);pick=id;}
    }
    if(!pick){notes.push_back(std::string("本车没有接近目标的")+label+"档，保留当前值。");return false;}
    if(readSlot(v,slot)!=int64_t(pick))out.push_back({slot,pick,false,std::string("目标")+label+" · "+partName(pick)});
    return true;
}
struct EventPlan {std::vector<Change> parts;std::vector<std::string> notes;};
EventPlan eventPlan(Vehicle v,const Course& c,int scope){
    EventPlan plan;
    auto& out=plan.parts;auto& notes=plan.notes;
    int family=tyreFamily();
    if(!familyAllows(family,c.tyre)||scope<0||scope>3)return plan;
    addTyre(v,c.tyre,c.alt,scope!=3,out,notes);
    if(family==1&&scope<=1)targetHeight(v,c.height,out,notes);
    if(family==1&&scope==0&&!g_locks.suspension){
        bool fullKit=false;for(const auto& x:out)if(x.slot==kTires||x.slot==kTiresRear)fullKit=true;
        if(!fullKit){
            notes.push_back("本车没有完整轮胎套件：保留现有轮胎，只调整原生车轮几何与性能件。");
            eventTargetGeo(v,0xAFF34718u,3,c.group==2?.04f:.02f,out,notes,"胎宽");
            eventTargetGeo(v,0x39D5E253u,1,.86f,out,notes,"轮毂尺寸");
            eventTargetGeo(v,0x70CC453Cu,2,.06f,out,notes,"车轮尺寸");
        }
    }
    if(scope||family==4)return plan;
    auto p=c.spec;
    auto stage=[&](uint32_t slot,int cap){
        bool motor=slot==kEngine;
        std::string label=motor?"发动机":"变速箱";
        std::string prefix=motor?"Engine Upgrade Stage ":"Transmission Upgrade Level ";
        auto cur=readSlot(v,slot);
        uint32_t pick=0;int rank=0,curRank=0;
        if(!g_locks.power&&cur>=0){
            auto curName=cur>0?rawName(uint32_t(cur)):std::string();
            if(curName.size()==prefix.size()+1&&curName.compare(0,prefix.size(),prefix)==0)curRank=curName.back()-'0';
            for(auto id:listed(slot)){
                auto n=rawName(id);
                if(n.size()<=prefix.size()||n.compare(0,prefix.size(),prefix))continue;
                if(n.size()>prefix.size()+1&&n.compare(prefix.size()+1,2," ("))continue;
                int r=n[prefix.size()]-'0';
                if(r<1||r>cap||!fitsModel(v,id))continue;
                if(r>rank||(r==rank&&(pick==0||id<pick))){rank=r;pick=id;}
            }
            if(pick&&curRank>rank)pick=0;  // 不为了赛事而降低已装的更高等级
        }
        if(pick)out.push_back({slot,pick,false,label+" "+std::to_string(rank)+" 级，按赛事目标取，若当前更高则不降级。"});
        else notes.push_back(label+(g_locks.power?"已锁定。":"保持当前等级，不降级。"));
    };
    stage(kEngine,p.engine);stage(kTrans,p.gear);
    if(g_locks.power||g_locks.suspension){
        notes.push_back("动力或悬挂锁定，保留综合调校和转向。");return plan;
    }
    uint32_t tune=0;float best=1e5f;
    auto old=readSlot(v,kTune);
    if(old>=0)for(auto id:listed(kTune)){
        auto d=smart::dataOf(id);
        if(!d||d->slot!=kTune||!d->hasRebound||!d->hasCompression||d->hasSteer||
           !d->children.empty()||(d->hasDrag&&d->drag>0)||!fitsModel(v,id))continue;
        float r=std::abs(d->rebound-p.rebound),a=std::abs(d->compression-p.compression);
        float b=d->hasBrake?std::abs(d->brake-p.brake):.16f;
        if(r>.06f||a>.05f||(d->hasBrake&&(d->brake<=0||b>.045f)))continue;
        float score=r+a+b;
        if(score<best||(score==best&&tune!=old&&(id==old||id<tune))){tune=id;best=score;}
    }
    if(tune){
        auto d=smart::dataOf(tune);
        std::string note=d->rebound>=.115f?"悬挂偏硬":d->rebound<.08f?"悬挂偏软":"悬挂适中";
        note+=!d->hasBrake?"，制动变化未知":d->brake>=.08f?"，较强制动":d->brake<.04f?"，温和制动":"，适中制动";
        out.push_back({kTune,tune,false,note+"。综合件同时调整压缩与回弹，可能改变风阻。"});
    }else notes.push_back("缺少匹配的综合件，保留悬挂阻尼和制动。");
    if(family==1&&scope==0&&!g_locks.power){
        static constexpr uint32_t kNativePerf[]={0xDA2AA669u,0xBA5DEDEEu,0x3850B474u,0x845694EEu,0xCF237743u};
        for(uint32_t ps:kNativePerf){
            if(readSlot(v,ps)<0)continue;
            uint32_t pick=bestPart(v,ps);
            if(!pick){for(uint32_t id:listed(ps))if(fitsModel(v,id)){pick=id;break;}}
            if(pick&&listedFor(v,ps,pick)&&fitsModel(v,pick)&&readSlot(v,ps)!=int64_t(pick))
                out.push_back({ps,pick,false,ps==0xCF237743u?"本车列出的氮气/Boost 件":ps==0xDA2AA669u?"本车列出的增压件":ps==0xBA5DEDEEu?"本车列出的进气件":ps==0x3850B474u?"本车列出的排气性能件":"本车列出的进气歧管性能件"});
        }
    }
    if(family!=1){notes.push_back("两轮车保留车高和转向。");return plan;}
    uint32_t rack=0;float curSteer=0;int64_t curRack=readSlot(v,kSteer);
    if(curRack>0){auto* d=smart::dataOf(uint32_t(curRack));if(d&&d->hasSteer)curSteer=d->steer;}
    if(curRack>=0)for(auto id:listed(kSteer)){
        auto d=smart::dataOf(id);
        if(d&&d->slot==kSteer&&d->hasSteer&&std::abs(d->steer-p.angle)<.01f&&
           d->children.empty()&&fitsModel(v,id)){rack=id;break;}
    }
    if(rack&&p.angle>curSteer+.001f)out.push_back({kSteer,rack,false,p.angle>1?"大转角，给低速急弯留余量。":"保持赛事目标转角，不降级。"});
    else notes.push_back("保持当前转向机（不为了转弯而降低配件等级）。");
    return plan;
}
