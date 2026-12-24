struct EventSpec {int engine,gear; float rebound,compression,brake,angle; const char* goal;};
struct Course {const char* title;const char* why;int tyre,alt;float height;int group;const char* series;EventSpec spec;};
// 1 road, 2 dirt, 3 motorcycle, 4 bicycle
int tyreFamily(){
    if(vehsmart::carClassOf(categoryOf())!=vehsmart::CarClass::Bike)return 1;
    bool moto=false,cycle=false;
    auto check=[&](uint32_t id){
        auto d=smart::dataOf(id);if(!d)return;
        if(d->gripId>=23&&d->gripId<=26)moto=true;
        if(d->gripId>=27&&d->gripId<=29)cycle=true;
    };
    for(auto id:modelParts(kGrip))check(id);
    if(!moto&&!cycle)for(auto id:listed(kGrip))check(id);
    return moto==cycle?0:moto?3:4;
}
bool familyAllows(int family,int id){
    if(family==3)return id>=23&&id<=25;
    if(family==4)return id>=27&&id<=29;
    return family==1&&vshop_compare::isCarGripId(id);
}
constexpr Course courses[]={
 {"街头跑车 / 城市计时","多弯街道先试运动胎，避开过低悬挂，减少路缘托底。",13,10,-.02f,1,"17",{3,3,0.116f,0.07f,0.08f,1.31f,"中高动力，兼顾急弯和刹车"}},
 {"雨天柏油","标准公路胎比运动胎受雨水影响小，保留现有高度。",10,7,0,1,"1347",{2,2,0.073f,0.06f,0.04f,0.95f,"温和动力，适中制动，保留车高"}},
 {"乡村砂石 / 矿区拉力","拉力沙地胎兼顾砂石与柏油，碎石更多可选全地形。",7,4,.045f,2,"27",{3,3,0.100f,0.06f,0.04f,0.95f,"略升高，兼顾碎石起伏和高速路段"}},
 {"硬石爬坡 / 混合山路","硬路与砂石交替，选择全地形胎并略微升高。",4,7,.075f,2,"267",{3,2,0.073f,0.06f,0.04f,1.31f,"升高底盘，留出急弯转角"}},
 {"湿地 / 沼泽冲刺","泥地胎在本组雨水、越野损失小。轮胎不能增加涉水深度。",1,4,.09f,2,"26",{2,2,0.05f,0.05f,0.02f,1.31f,"柔和动力和悬挂，适合低速泥泞路"}},
 {"普通组 / 铺装赛道","干燥柏油可用赛道胎。多弯且路况复杂时可试运动胎。",19,13,-.03f,1,"3",{4,3,0.116f,0.07f,0.08f,0.95f,"高动力，降低车身，加强制动"}},
 {"超跑组 / 圈速","干地优先赛道胎，公路损失低。雨天和砂石损失大。",19,13,-.04f,1,"37",{4,3,0.159f,0.08f,0.12f,0.95f,"低车身，偏硬悬挂，重刹优先"}},
 {"直线加速 / Dragway","干燥直线先试直线胎，雨天损失高。未实测起步时间。",16,13,0,1,"367",{4,3,0.15f,0.07f,0.06f,0.95f,"动力优先，保留车高，适中制动"}},
 {"短道淘汰 / 铺装","弯道密集先试运动胎，保留路缘余量。平整干地可试赛道胎。",13,19,-.02f,1,"4",{3,3,0.116f,0.07f,0.08f,1.31f,"低车身，大转角，侧重入弯制动"}},
 {"短道淘汰 / 土路","松散土路用全地形胎，泥泞时换泥地胎。",4,1,.04f,2,"4",{3,2,0.1f,0.06f,0.04f,1.31f,"略升高，大转角，应对连续土弯"}},
 {"泥地竞速 / 泥地挑战","泥卡车、四轮 ATV 优先泥地胎。适度升高以防车底擦地。",1,4,.075f,2,"6",{3,3,0.073f,0.06f,0.04f,0.95f,"升高底盘，兼顾动力与起伏"}},
 {"跋山爬坡 / 松土陡坡","泥地胎配高底盘。升高增加离地间隙，也可能降低侧向稳定性。",1,4,.15f,2,"267",{3,2,0.05f,0.05f,0.02f,1.31f,"高底盘，大转角，偏软悬挂"}},
 {"椭圆赛 / 椭圆挑战","土质椭圆先试全地形，泥泞换泥地胎。铺装椭圆按公路赛选。",4,1,.03f,2,"6",{3,3,0.1f,0.06f,0.04f,0.95f,"小幅升高，中等动力，适合连续弯"}},
 {"滞空时间 / 特技跳跃","土坡起跳选全地形，落地留间隙。滞空还取决于速度与坡度。",4,13,.06f,2,"67",{4,3,0.159f,0.12f,0.06f,0.95f,"提高车高和压缩阻尼，给落地留余量"}},
 {"摩托街道 / 雨天","公路摩托胎比运动摩托胎受雨水影响小。",23,24,0,3,"37",{2,2,0.073f,0.06f,0.04f,0,"温和动力，适中制动"}},
 {"摩托组 / 铺装计时","干地弯道、直线计时选运动摩托胎。湿滑路面换公路摩托胎。",24,23,0,3,"37",{4,3,0.116f,0.07f,0.08f,0,"高动力，侧重制动"}},
 {"越野摩托 / 泥地跳台","越野摩托胎适合泥地、山坡和土坡跳台，柏油路损失大。",25,0,0,3,"67",{3,2,0.05f,0.05f,0.02f,0,"中等动力，偏软悬挂"}},
 {"自行车公路计时","铺装路优先公路自行车胎。",29,28,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}},
 {"自行车混合路线","通用胎适合铺装和零碎土路。",28,29,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}},
 {"山地自行车","松土山地优先越野自行车胎。",27,28,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}}
};
std::string tyreLabel(int n){
    const char* name=n==23?"公路摩托胎":n==24?"运动摩托胎":n==25?"越野摩托胎":n==27?"山地自行车胎":n==28?"通用自行车胎":n==29?"公路自行车胎":n==1?"泥地胎":n==4?"全地形胎":n==7?"拉力沙地胎":n==10?"标准公路胎":n==13?"运动胎":n==16?"直线胎":n==19?"赛道胎":"轮胎";
    return std::string(name)+" #"+std::to_string(n);
}
uint32_t chooseTyreKit(Vehicle v,uint32_t grip){
    if(!grip||g_locks.grip||g_locks.rim||g_locks.suspension)return 0;
    uint32_t best=0;int cost=100;
    for(auto id:listed(kTires)){
        auto* d=smart::dataOf(id);if(!d||d->slot!=kTires||!fitsModel(v,id))continue;
        bool target=false,ok=true,tread=false;int changes=0;
        for(auto c:d->children){
            switch(c.first){
            case kGrip:target=c.second==grip;break;
            case 0x892F1B11u:tread=true;break;
            case 0x17937B6Au:case 0x85BE39BEu:case 0x142F3ECCu:case 0x9FF02482u:case 0xFD903EB7u:break;
            default:ok=false;
            }
            auto* child=smart::dataOf(c.second);
            if(!ok||!child||child->slot!=c.first||!child->children.empty()){ok=false;break;}
            auto cur=readSlot(v,c.first);if(cur<0){ok=false;break;}
            if(cur!=c.second)++changes;
        }
        if(target&&tread&&ok&&changes<cost){best=id;cost=changes;}
    }
    return best;
}
void addTyre(Vehicle v,int n,int alt,bool complete,std::vector<Change>& list,std::vector<std::string>& notes){
    if(!n)return;
    if(g_locks.grip){notes.push_back("轮胎抓地已锁定。");return;}
    for(int num:{n,alt}){
        if(!familyAllows(tyreFamily(),num))continue;
        auto id=gripIdFromNumber(num);
        if(!id)continue;
        auto kit=complete?chooseTyreKit(v,id):0;
        if(!kit&&(!listedFor(v,kGrip,id)||!fitsModel(v,id)||readSlot(v,kGrip)<0))continue;
        auto name=tyreLabel(num);
        if(num!=n)notes.push_back("首选不适配，改用"+name+"。");
        if(kit){
            list.push_back({kTires,kit,false,name+"整套，连同胎面和胎壁一起换"});
            if(kitInstalled(v,kTires,kit,0))notes.push_back(name+"整套已装好。");
        }else{
            list.push_back({kGrip,id,false,name+"，只换抓地配方"});
            if(complete)notes.push_back("整套未通过适配或锁定检查，仅用"+name+"抓地配方。");
            if(readSlot(v,kGrip)==id)notes.push_back(name+"已装好。");
        }
        return;
    }
    notes.push_back("首选和备选胎均不可用，保留现有轮胎。");
}
void targetHeight(Vehicle v,float target,std::vector<Change>& list,std::vector<std::string>& notes){
    if(tyreFamily()!=1)return;
    if(target==0){notes.push_back("保留当前车高。");return;}
    if(g_locks.suspension){notes.push_back("悬挂已锁定。");return;}
    auto pick=[&](uint32_t slot){
        uint32_t id=0;float delta=1e5f;
        for(auto item:listed(slot)){
            auto d=smart::dataOf(item);
            if(!d||!d->hasHeight||!fitsModel(v,item))continue;
            float h=d->height;
            if((target!=0&&target*h<=0)||std::abs(h-target)>std::max(.016f,std::abs(target)*.65f))continue;
            if(std::abs(h-target)<delta){delta=std::abs(h-target);id=item;}
        }
        return id;
    };
    auto one=[&](uint32_t slot,uint32_t id){
        list.push_back({slot,id,false,"目标车高 · "+partName(id)});
        if(readSlot(v,slot)==id)notes.push_back(slotName(slot)+"已在目标档。");
    };
    auto all=pick(kSusp),front=pick(kRideFront),rear=pick(kRideRear);
    if(all&&readSlot(v,kSusp)>=0)one(kSusp,all);
    else if(front&&rear&&readSlot(v,kRideFront)>=0&&readSlot(v,kRideRear)>=0){one(kRideFront,front);one(kRideRear,rear);}
    else notes.push_back("没有接近目标的可读悬挂档，保留车高。");
}
void coursePower(Vehicle v,std::vector<Change>& list){
    if(g_locks.power)return;
    for(auto s:{kEngine,kBrakes,kTrans}){
        auto id=bestPart(v,s);
        if(id&&listedFor(v,s,id)&&fitsModel(v,id)&&readSlot(v,s)>=0)list.push_back({s,id,false,"本车兼容升级"});
    }
}
