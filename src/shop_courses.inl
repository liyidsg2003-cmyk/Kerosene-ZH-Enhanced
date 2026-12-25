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
// Recommendation basis: decoded part data (data/parts_compare.tsv: grip losses, height, brake/drag/steer)
// combined with common GTA tuning guidance: less loss / more stability on wet and dirt, moderate ride height
// for street/road racing, stiffer damping and more brake for track, narrower/less extreme setups for daily.
// These are guidance-based starting points, not measured lap times or guaranteed in-game test results.
inline const char* courseBasisZh(){return "依据配件解码数据与公开攻略共识：湿滑/土路优先更低路面损失，街道/弯道保留离地间隙，直线优先低损失胎；没有独立制动升级件，制动主要靠轮胎与综合调校；涡轮/进气/氮气为可选动力项（攻略说法：氮气通常不改赛事评级但会占用按键，待实测）。均为未实测起点，以实车试跑与赛事评级上限为准。";}
constexpr Course courses[]={
 {"街头跑车 / 城市计时","多弯街道先试运动胎，避开过低悬挂，减少路缘托底。以实车试跑为准。",13,10,-.02f,1,"17",{3,3,0.116f,0.07f,0.08f,1.31f,"中高动力，兼顾急弯和刹车"}},
 {"雨天柏油","湿滑柏油优先标准公路胎（综合均衡、柏油损失低）或全地形胎（湿地损失更低但柏油损失较高）；没有独立雨胎，按综合损失取舍，保留现有高度。以实车试跑为准。",10,4,0,1,"1347",{2,2,0.073f,0.06f,0.04f,0.95f,"温和动力，适中制动，保留车高"}},
 {"乡村砂石 / 矿区拉力","混合砂石与柏油优先全地形胎；柏油占比高可选拉力胎，烂泥/陡坡换泥地胎。逐步升高。以实车试跑为准。",4,7,.045f,2,"27",{3,3,0.100f,0.06f,0.04f,0.95f,"略升高，兼顾碎石起伏和高速路段"}},
 {"硬石爬坡 / 混合山路","硬路与砂石交替，选择全地形胎并略微升高。",4,7,.075f,2,"267",{3,2,0.073f,0.06f,0.04f,1.31f,"升高底盘，留出急弯转角"}},
 {"湿地 / 沼泽冲刺","泥地胎在本组雨水、越野损失小。轮胎不能增加涉水深度。",1,4,.09f,2,"26",{2,2,0.05f,0.05f,0.02f,1.31f,"柔和动力和悬挂，适合低速泥泞路"}},
 {"普通组 / 铺装赛道","干燥柏油优先赛道胎；湿地或复杂路况降低到运动胎更稳。先看赛事评级上限，再决定引擎等级。以实车试跑为准。",19,13,-.03f,1,"3",{4,3,0.116f,0.07f,0.08f,0.95f,"高动力，降低车身，综合调校加强制动"}},
 {"超跑组 / 圈速","干地优先赛道胎；雨天或砂石换运动/标准胎；超跑评级常超街头赛上限，先确认赛事允许范围，必要时降引擎等级。",19,13,-.04f,1,"37",{4,3,0.159f,0.08f,0.12f,0.95f,"低车身，偏硬悬挂，综合调校重刹优先"}},
 {"直线加速 / Dragway","干燥直线先试直线胎；雨天换运动/全地形；纯直线可试 Drag 胎（与直线胎同配方，不重复推荐轮组）；先看赛事评级上限，起步时间以实测为准。攻略说法/待实测。",16,13,0,1,"367",{4,3,0.15f,0.07f,0.06f,0.95f,"动力优先，保留车高，适中制动"}},
 {"短道淘汰 / 铺装","弯道密集先试运动胎，保留路缘余量；平整干地可试赛道胎。以实车试跑为准。",13,19,-.02f,1,"4",{3,3,0.116f,0.07f,0.08f,1.31f,"低车身，大转角，侧重入弯制动"}},
 {"短道淘汰 / 土路","松散土路用全地形胎，泥泞时换泥地胎。",4,1,.04f,2,"4",{3,2,0.1f,0.06f,0.04f,1.31f,"略升高，大转角，应对连续土弯"}},
 {"跋山爬坡 / 松土陡坡","泥地胎配高底盘。升高增加离地间隙，也可能降低侧向稳定性。",1,4,.15f,2,"267",{3,2,0.05f,0.05f,0.02f,1.31f,"高底盘，大转角，偏软悬挂"}},
 {"椭圆赛 / 椭圆挑战","土质椭圆先试全地形，泥泞换泥地胎。铺装椭圆按公路赛选。",4,1,.03f,2,"6",{3,3,0.1f,0.06f,0.04f,0.95f,"小幅升高，中等动力，适合连续弯"}},
 {"滞空时间 / 特技跳跃","土坡起跳选全地形，落地留间隙。滞空还取决于速度与坡度。",4,13,.06f,2,"67",{4,3,0.159f,0.12f,0.06f,0.95f,"提高车高和压缩阻尼，给落地留余量"}},
 {"摩托街道 / 雨天","公路摩托胎比运动摩托胎受雨水影响小。",23,24,0,3,"37",{2,2,0.073f,0.06f,0.04f,0,"温和动力，适中制动"}},
 {"摩托组 / 铺装计时","干地弯道、直线计时选运动摩托胎。湿滑路面换公路摩托胎。",24,23,0,3,"37",{4,3,0.116f,0.07f,0.08f,0,"高动力，侧重制动"}},
 {"越野摩托 / 泥地跳台","越野摩托胎适合泥地、山坡和土坡跳台，柏油路损失大。",25,0,0,3,"67",{3,2,0.05f,0.05f,0.02f,0,"中等动力，偏软悬挂"}},
 {"自行车公路计时","铺装路优先公路自行车胎。",29,28,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}},
 {"自行车混合路线","通用胎适合铺装和零碎土路。",28,29,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}},
 {"山地自行车","松土山地优先越野自行车胎。",27,28,0,4,"8",{0,0,0,0,0,0,"只换自行车胎"}},
 // 泥地俱乐部具体赛事（攻略：PowerPyx / GTA6Wiki；Sanchez 全改+氮气，Dirt Track/Hill/Oval/Air Time/Drag 均为计时）
 {"泥地俱乐部 · 滞空时间（保守）","30 秒 1600 分，飞坡反转；先保落地余量，轻量动力与柔和压缩。攻略建议全改 Sanchez + 氮气；本车按可用件匹配。",4,1,.045f,2,"26",{2,2,0.073f,0.06f,0.04f,0.95f,"中动力，柔和压缩，飞坡落地留余量"}},
 {"泥地俱乐部 · 滞空时间（均衡）","30 秒 1600 分，飞坡反转；中等升高与较强制动/压缩，配合氮气。",4,1,.06f,2,"26",{3,3,0.116f,0.07f,0.08f,0.95f,"中高动力，压缩略硬，给落地留余量"}},
 {"泥地俱乐部 · 滞空时间（激进）","30 秒 1600 分，飞坡反转；高动力+较硬压缩，吃满氮气与起跳速度，风险高。",4,1,.06f,2,"26",{4,3,0.159f,0.12f,0.06f,0.95f,"高动力，硬压缩，优先起跳速度"}},
 {"泥地俱乐部 · 直线加速（保守）","Drag Trial 走中间干地，起步全氮气；保守档保留中动力与适中调校，先练路线。",4,7,0,2,"26",{3,2,0.10f,0.06f,0.04f,0.95f,"中动力，直线干地，适度起步"}},
 {"泥地俱乐部 · 直线加速（均衡）","Drag Trial 走中间干地，起步全氮气；均衡档高动力+直线取向调校。",4,7,0,2,"26",{4,3,0.15f,0.07f,0.06f,0.95f,"高动力，直线干地，氮气起步"}},
 {"泥地俱乐部 · 直线加速（激进）","Drag Trial 走中间干地，起步全氮气；激进档顶格动力与直线调校，适合短直线。",4,7,0,2,"26",{4,3,0.159f,0.08f,0.12f,0.95f,"顶格动力，直线干地，全程氮气"}},
 {"泥地俱乐部 · 爬坡（保守）","Hill Climb 20 秒登顶；泥地胎+逐步升高，柔和动力避免打滑。",1,4,.09f,2,"26",{2,2,0.05f,0.05f,0.02f,1.31f,"中等动力，软悬挂，稳步爬坡"}},
 {"泥地俱乐部 · 爬坡（均衡）","Hill Climb 20 秒登顶；泥地胎+升高 15cm，偏软悬挂与大转角。",1,4,.15f,2,"26",{3,2,0.05f,0.05f,0.02f,1.31f,"中高动力，软悬挂，大转角爬坡"}},
 {"泥地俱乐部 · 爬坡（激进）","Hill Climb 20 秒登顶；泥地胎+高底盘，顶格动力+氮气冲坡，注意侧倾。",1,4,.15f,2,"26",{4,3,0.05f,0.05f,0.02f,1.31f,"高动力，软悬挂，冲坡优先"}},
 {"泥地俱乐部 · 泥地多弯（保守）","Dirt Track Trial 2:45 连续土路弯道；泥地/全地形胎+小幅升高，先保抓地与车身稳定。",4,1,.045f,2,"26",{2,2,0.10f,0.06f,0.04f,1.31f,"中动力，大转角，连续土弯稳定"}},
 {"泥地俱乐部 · 泥地多弯（均衡）","Dirt Track Trial 2:45 连续土路弯道；泥地胎+升高 7.5cm，大转角与适中制动。",1,4,.075f,2,"26",{3,3,0.10f,0.06f,0.04f,1.31f,"中高动力，大转角，连续土弯"}},
 {"泥地俱乐部 · 泥地多弯（激进）","Dirt Track Trial 2:45 连续土路弯道；泥地胎+略高车身，高动力与较强制动，适合熟悉路线。",1,4,.09f,2,"26",{4,3,0.116f,0.07f,0.08f,1.31f,"高动力，大转角，连续土弯快跑"}},
 {"泥地俱乐部 · 椭圆赛（保守）","Oval Trial 20 秒一圈土质椭圆；全地形胎+小幅升高，偏大转角应对持续转向。",4,1,.02f,2,"26",{2,2,0.10f,0.06f,0.04f,1.31f,"中动力，大转角，土质椭圆稳跑"}},
 {"泥地俱乐部 · 椭圆赛（均衡）","Oval Trial 20 秒一圈土质椭圆；全地形胎+升高 3cm，中高动力与大转角。",4,1,.03f,2,"26",{3,3,0.10f,0.06f,0.04f,1.31f,"中高动力，大转角，椭圆均衡"}},
 {"泥地俱乐部 · 椭圆赛（激进）","Oval Trial 20 秒一圈土质椭圆；全地形胎+升高 4cm，高动力与较强制动，保持连续转向。",4,1,.04f,2,"26",{4,3,0.116f,0.07f,0.08f,1.31f,"高动力，大转角，椭圆冲刺"}}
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
void addTyre(Vehicle v,int n,int alt,bool,std::vector<Change>& list,std::vector<std::string>& notes){
    // 只用游戏原生 Tires 槽的真实轮胎套件，绝不写 Tire Grip（抓地力配方）。
    if(!n)return;
    if(g_locks.grip){notes.push_back("轮胎已锁定。");return;}
    bool tried=false,missing=false;
    for(int num:{n,alt}){
        if(!num||!familyAllows(tyreFamily(),num))continue;
        auto id=gripIdFromNumber(num);
        if(!id)continue;
        auto kit=chooseTyreKit(v,id);
        auto name=tyreLabel(num);
        if(kit){
            if(tried&&num!=n)notes.push_back("首选不适配，改用"+name+"。");
            list.push_back({kTires,kit,false,name+"整套轮胎，连同胎面/胎壁一起换"});
            if(kitInstalled(v,kTires,kit,0))notes.push_back(name+"整套已装好。");
            return;
        }
        tried=true;missing=true;
    }
    if(missing) notes.push_back("本车没有可用整套轮胎套件，保留现有轮胎；不使用抓地力配方。");
    else notes.push_back("首选和备选轮胎均不可用，保留现有轮胎。");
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
