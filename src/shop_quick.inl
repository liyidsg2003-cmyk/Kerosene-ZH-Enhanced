#include "shop_quick.h"
int allDialsPage=-1,quickPage=-1,quickMode=0,quickFocus=-1;
struct Dial {const char* label;uint32_t all,front,rear;int field;const char* hint;};
constexpr Dial dials[]={
    {"轮毂直径",0x39D5E253u,0xC603838Cu,0x8CBB1281u,1,"左小右大。改变轮圈大小，不换胎质。"},
    {"轮胎宽度",0xAFF34718u,0x5B3D6626u,0x3E67C803u,3,"左窄右宽。过宽可能蹭轮拱。"},
    {"车高",0xE6DE018Fu,0x5DABD1FEu,0xD2BA6A19u,-1,"左降右升。过低可能蹭底。"},
    {"轮距",0x2709D15Cu,0x45331854u,0x7C20A488u,4,"左收右扩。改变左右轮间距，可能影响转向。"},
    {"倾角",0x22102152u,0xF75A745Au,0x96C92330u,6,"左负右正。负倾角通常让轮顶向内，可能影响抓地。"},
    {"车轮尺寸",0x70CC453Cu,0x011A656Du,0xF58F0E57u,2,"左小右大。整轮过大可能蹭车身。"},
    {"轮毂偏距",0x6132676Bu,0x53C722E4u,0x3DB98196u,8,"左减右增。改变车轮相对安装面的位置。"},
    {"垫距",0x8B99C9BCu,0xE2CC7268u,0x79259AC6u,5,"左减右增。加垫可能让车轮外凸。"}
};
bool axisFor(Vehicle v,const Dial& d,uint32_t slot,quickshop::Axis& a){
    if(listed(slot).empty())return false;
    a.slot=slot;a.before=readSlot(v,slot);
    if(a.before<0)return false;
    auto value=[&](uint32_t id,float& x){
        auto p=smart::dataOf(id);if(!p||p->slot!=slot)return false;
        if(d.field<0){if(!p->hasHeight)return false;x=p->height;}
        else {if(!p->hasGeo||p->geoN<=d.field)return false;x=p->geo[d.field];}
        return std::isfinite(x);
    };
    if(a.before&&!value(uint32_t(a.before),a.base))return false;
    std::map<float,uint32_t> choices;
    for(auto id:listed(slot)){
        float x;if(!value(id,x)||!fitsModel(v,id)||!smart::dataOf(id)->children.empty())continue;
        if(d.field==1&&x<=0)continue;
        choices.emplace(x,id);
    }
    a.prepare(choices);return a.steps.size()>1;
}
void sliders(ui::Menu& m,bool focused=false,bool stance=false,bool all=false){
    init();auto v=game::vehicle();if(!game::exists(v))return;
    car(false);
    if(g_locks.suspension){m.info("尺寸已锁定","在姿态与车轮中解除悬挂锁。");return;}

    if(!focused)m.list("调整范围",&quickMode,{"前后同步","只调前轮","只调后轮"},"左右切换。分轴时只显示该轴可调项目。",[]{ui::refresh();}).noSave();
    int count=0;
    for(int i=0;i<int(sizeof(dials)/sizeof(*dials));++i){
        if(focused&&i!=quickFocus)continue;
        auto d=dials[i];
        if(!focused&&!all&&stance==(d.field>=1&&d.field<=3))continue;
        auto q=std::make_shared<quickshop::Scale>();
        quickshop::Axis a,b;
        if(quickMode==0){
            if(axisFor(v,d,d.all,a))q->axes={a};
            else if(axisFor(v,d,d.front,a)&&axisFor(v,d,d.rear,b))q->axes={a,b};
        }else if(axisFor(v,d,quickMode==1?d.front:d.rear,a))q->axes={a};
        if(!q->prepare())continue;
        ++count;
        std::string name=std::string(quickMode==1?"前轮":quickMode==2?"后轮":"")+d.label;
        std::vector<std::string> opts;
        for(int j=0;j<=q->last;++j){
            auto x=q->target(q->axes.front(),j).first;
            std::string opt=smart::fmtNum(x);
            if(q->axes.size()==2)opt+="/"+smart::fmtNum(q->target(q->axes.back(),j).first);
            if(j==q->home)opt=(q->axes.size()==1&&q->axes[0].before==0)?"原厂":"当前 "+opt;
            opts.push_back(opt);
        }
        auto model=game::modelOf(v);
        auto choose=[q,v,model,name,i]{
            return live::pick(v,"geo"+std::to_string(i)+"/"+std::to_string(quickMode)+"/"+std::to_string(q->pos),name,[q,v,model,name]{
                live::List changes;
                if(game::vehicle()!=v||!game::exists(v)||game::modelOf(v)!=model||g_locks.suspension)return changes;
                for(auto& axis:q->axes){
                    if(readSlot(v,axis.slot)!=axis.before)return live::List{};
                    auto id=q->target(axis,q->pos).second;
                    changes.push_back({axis.slot,id,false,name});
                }
                return changes;
            });
        };
        m.list(name,&q->pos,opts,d.hint,[q,choose,v,model]{
            const int pos=q->pos;
            live::leave();q->pos=pos;
            if(pos==q->home)return;
            if(!game::exists(v)||game::vehicle()!=v||game::modelOf(v)!=model||!choose().preview(true)){
                q->pos=q->home;return;
            }
            live::slider=ui::liveSelected();live::resetSlider=[q]{q->pos=q->home;};
        }).noWrap().noSave().onEnter([q,v,model,name,focused,i,choose]{
            if(!game::exists(v)||game::vehicle()!=v||game::modelOf(v)!=model||hasPending(v)||g_locks.suspension)return;
            if(q->pos==q->home){
                const auto prefix="geo"+std::to_string(i)+"/"+std::to_string(quickMode)+"/";
                for(const auto& entry:live::history){
                    if(entry.first.rfind(prefix,0)==0 && live::matches(entry.second)){
                        auto undo=choose();undo.key=entry.first;undo();return;
                    }
                }
                if(focused)ui::pop();else{quickFocus=i;ui::push(quickPage);}return;
            }
            choose()();
            // Keep the selected dial available for a second A after verification.
        }).desc([q,d]{
            return std::string(d.hint)+(q->axes.size()==2?" 前/后。":"")+
              (q->pos==q->home?" 左右试装，A 确认，再按 A 还原。":" A 应用，B 放弃。")+std::to_string(q->pos+1)+"/"+std::to_string(q->last+1);
        });
    }
    if(!count)m.info("暂无可调档位","试试切换调整范围，或到下方单件列表查看本车配件。");
}
bool sparks=false;
int sparkAxle=0;
void sparkTick(double now){
    static double next=0;
    static bool warned=false;
    if(!sparks){warned=false;return;}
    auto v=game::vehicle();
    if(!game::exists(v)){sparks=false;return;}
    if(now<next)return;
    next=now+0.16;
    if(ENTITY::GET_ENTITY_SPEED(v)<2.f||ENTITY::IS_ENTITY_IN_AIR(v))return;
    constexpr uint32_t core=0xC27BFEA1u;
    if(!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(core)){STREAMING::REQUEST_NAMED_PTFX_ASSET(core);return;}
    int n=0;
    for(auto name:{"wheel_lf","wheel_rf","wheel_lr","wheel_rr"}){
        bool front=name[7]=='f';
        if((sparkAxle==1&&!front)||(sparkAxle==2&&front))continue;
        int bone=ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(v,int(util::joaat(name)));
        if(bone<=0)continue;
        auto p=ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(v,bone);
        auto local=ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v,p);
        if(!(std::abs(local.x)>.15f&&std::abs(local.x)<3.f&&std::abs(local.y)<6.f&&std::abs(local.z)<2.f))continue;
        p.z-=.24f;
        GRAPHICS::USE_PARTICLE_FX_ASSET(int(core));
        vh::invoke<int>(0xAEF262DAD70A4BA1ull,int(util::joaat("ent_amb_electric_sparks_lrg")),p,Vector3{},.32f,FALSE,FALSE,FALSE);
        ++n;
    }
    if(!n&&!warned){warned=true;util::notify("%s","未找到对应车轮位置，已跳过火花。");}
}
