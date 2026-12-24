struct EventPlan {std::vector<Change> parts;std::vector<std::string> notes;};
EventPlan eventPlan(Vehicle v,const Course& c,int scope){
    EventPlan plan;
    auto& out=plan.parts;auto& notes=plan.notes;
    int family=tyreFamily();
    if(!familyAllows(family,c.tyre)||scope<0||scope>3)return plan;
    addTyre(v,c.tyre,c.alt,scope!=3,out,notes);
    if(family==1&&scope<=1)targetHeight(v,c.height,out,notes);
    if(scope||family==4)return plan;
    auto p=c.spec;
    auto stage=[&](uint32_t slot,int cap){
        bool motor=slot==kEngine;
        std::string label=motor?"发动机":"变速箱";
        std::string prefix=motor?"Engine Upgrade Stage ":"Transmission Upgrade Level ";
        auto cur=readSlot(v,slot);
        uint32_t pick=0;int rank=0;
        if(!g_locks.power&&cur>=0)for(auto id:listed(slot)){
            auto n=rawName(id);
            if(n.size()<=prefix.size()||n.compare(0,prefix.size(),prefix))continue;
            if(n.size()>prefix.size()+1&&n.compare(prefix.size()+1,2," ("))continue;
            int r=n[prefix.size()]-'0';
            if(r<1||r>cap||r<rank||!fitsModel(v,id))continue;
            if(r==rank&&(pick==cur||(id!=cur&&id>pick)))continue;
            rank=r;pick=id;
        }
        if(pick)out.push_back({slot,pick,false,label+" "+std::to_string(rank)+" 级，按赛事目标选择，可能低于原档。"});
        else notes.push_back(label+(g_locks.power?"已锁定。":"无可核对等级，保留。"));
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
    if(family!=1){notes.push_back("两轮车保留车高和转向。");return plan;}
    uint32_t rack=0;
    if(readSlot(v,kSteer)>=0)for(auto id:listed(kSteer)){
        auto d=smart::dataOf(id);
        if(d&&d->slot==kSteer&&d->hasSteer&&std::abs(d->steer-p.angle)<.01f&&
           d->children.empty()&&fitsModel(v,id)){rack=id;break;}
    }
    if(rack)out.push_back({kSteer,rack,false,p.angle>1?"大转角，给低速急弯留余量。":"较小转角，限制打满方向时的角度。"});
    else notes.push_back("无对应转角的转向机，保留原件。");
    return plan;
}
