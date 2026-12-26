// Kerosene - smart tuning pages (0.15.0).  Included by vehshop.cpp after smartsuite.inl.
// Main page order (fixed by the plan): 本车推荐、性能预设、姿态与外观、当前配置、我的方案、撤销上次改装、选项.
// Hovering is read-only; A opens a preview/confirm page; B leaves without writing the vehicle.

namespace smartui {

using namespace smartsuite;

int g_smart = -1, g_rec = -1, g_presets = -1, g_style = -1, g_current = -1, g_plansPage = -1,
    g_undoPage = -1, g_options = -1, g_preview = -1, g_presetDetail = -1, g_styleDetail = -1;

// The change list (or single choice) the preview page shows and applies.
std::vector<Change> g_pending;
std::string g_pendingWhat;
int g_styleIdx = 0;
bool g_styleFull = false;       // mode 2: whole-car styling (mode 1: stance only)
int g_styleMode = 1;            // 0 stance only, 1 full style
int g_recIdx = 0;
int g_presetIdx = 0;
int g_currentBaseAt = 0;        // tick when the preview's baseline was read
Vehicle g_previewVehicle{};
int64_t g_previewModel = 0;
bool eventPreview=false;
std::string g_styleNote;   // skipped-rule notes from the last style preview (shown in the preview page)
std::map<uint32_t, int64_t> g_previewBaseline;   // slot -> fitted value when the preview was opened

int extraPageId();
// text helpers
std::string T(const char* zh, const char* en) { return smart::zh() ? zh : en; }
std::string itemLine(uint32_t slot, uint32_t item) {
    return slotName(slot) + "：" + (item ? itemName(item) : T("卸下/保持空", "removed/empty"));
}

// ---- preview page: the single change list, with 应用 and 退出 ----
int rollType=0;
std::string rollKey;
live::Pick rollPick(){
    return live::pick(g_previewVehicle,rollKey,g_pendingWhat,[]{
        for(auto& kv:g_previewBaseline)if(readSlot(g_previewVehicle,kv.first)!=kv.second){
            util::notify("%s：原件变化，请重新抽取。",slotName(kv.first).c_str());return live::List{};
        }
        return g_pending;
    });
}
void rollRows(ui::Menu& m,Vehicle v){
    m.action("再换一套","按 A 随机下一套并立即试装。下移确认，直接返回或关菜单会取消。",[k=rollType]{
        if(live::checking(game::vehicle())||hasPending(game::vehicle()))return util::notify("%s","正在核对已装配件，请稍后再抽。");
        rework::reroll(k);
    });
    m.action("确认安装","保留当前试装，未生效的部位保留原件。",[]{
        if(rollPick().confirmPage()){
            rework::invalidateLiveRating();g_pending.clear();rollKey.clear();ui::pop();
        }
    }).val([]{return !rollKey.empty()&&live::trial.key==rollKey?"试装中":"未试装";});
    if(g_pending.empty()){m.info("没有匹配项","检查本车支持的配件和锁定设置。");return;}
    for(size_t i=0;i<g_pending.size();++i){
        auto c=g_pending[i];
        const auto slot=c.slot;
        auto ids=std::make_shared<std::vector<uint32_t>>();
        std::vector<std::string> labels;
        int selected=-1;
        auto pool=slot==kRims?rimChoices(v):listed(slot);
        for(auto id:pool){
            if(!id||!fitsModel(v,id))continue;
            if(rollType==7&&rework::patternKind(id)!=1)continue;
            auto d=smart::dataOf(id);
            // An empty compare slot is unknown (not a conflict); only a different known slot blocks.
            if(d&&d->slot&&d->slot!=slot)continue;
            if(d&&!d->children.empty()&&!(slot==shopkit::finish&&shopkit::material(id,smart::dataOf)))continue;
            if((rollType==1||rollType>=5)&&d&&!vshop_compare::isCosmeticOnly(*d))continue;
            if(id==c.item)selected=int(ids->size());
            ids->push_back(id);
            labels.push_back(slot==shopkit::finish?rework::finishName(id):partName(id));
        }
        if(selected<0||ids->size()<2){m.info(slotName(slot),"本车没有其他可独立切换的选件。",[id=c.item]{return partName(id);});continue;}
        auto pos=std::make_shared<int>(selected);
        m.list(slotName(slot),pos.get(),labels,"左右单独调整这一项，其余试装保留。到上方确认安装。",[i,ids,pos,v,key=rollKey]{
            if(key!=rollKey||i>=g_pending.size()||!rollPick().current()||game::vehicle()!=v)return;
            auto old=g_pending[i].item;
            auto restoreIndex=[&]{*pos=int(std::find(ids->begin(),ids->end(),old)-ids->begin());};
            auto next=ids->at(size_t(*pos));
            if(!rollPick().adjustPage(g_pending[i].slot,next)){
                restoreIndex();util::notify("%s：此选件无法单独试装。",slotName(g_pending[i].slot).c_str());return;
            }
            g_pending[i].item=next;
        }).noSave();
    }
    if(!g_styleNote.empty())m.info("说明",g_styleNote);
    m.action("保存为方案…","保存当前选件列表，仍需确认才会安装。",[v]{
        auto list=g_pending;ui::textInput("方案名称","",[v,list](const std::string& name){
            if(game::vehicle()==v&&game::exists(v)&&!saveCurrentPlan(v,list,util::trim(name)))util::notify("%s","保存失败。");
        });
    });
}
void buildPreview(ui::Menu& m) {
    m.title = g_pendingWhat;
    const Vehicle v = game::vehicle();
    const bool same = game::exists(v) && g_previewVehicle == v && !vehsmart::previewStale(0, 0, g_previewModel, int64_t(game::modelOf(v)));
    if (!same) { m.info(T("车辆已变化", "Vehicle changed"), T("预览已失效。返回智能改装重新选择。", "This preview is stale. Go back and pick again.")); return; }
    if (!canRead(v)) { m.info(T("读不到本车配置", "Vehicle unreadable"), T("无法生成可核对的清单。", "Cannot build a verifiable list.")); return; }
    if(rollType){rollRows(m,v);return;}
    // plan: a preview is discarded when its baseline changed (parts applied/undone elsewhere)
    bool baseChanged = false;
    for (const Change& ch : g_pending) {
        const auto it = g_previewBaseline.find(ch.slot);
        if (it == g_previewBaseline.end()) continue;
        std::map<uint32_t, int64_t> nowOne{{ch.slot, readSlot(v, ch.slot)}};
        std::map<uint32_t, int64_t> baseOne{{ch.slot, it->second}};
        if (vehsmart::baselineChanged(baseOne, nowOne, ch.slot)) { baseChanged = true; break; }
    }
    if (baseChanged) {
        m.info(T("基准已变化", "Baseline changed"), T("这辆车的当前配置在预览后改变了，旧预览已失效。返回智能改装重新选择。", "This vehicle's fitted configuration changed after the preview; the old preview is stale. Go back and pick again."));
        m.action(T("返回", "Back"), T("不修改车辆。", "Leave without writing the vehicle."), [] { ui::pop(); });
        return;
    }
    // plan: a preview is discarded while an install/verification is still in flight (正在安装时废弃旧预览)
    if (busyWith(v)) {
        m.info(T("正在安装/核对，旧预览已废弃", "Installing/verifying; old preview discarded"),
               T("上一批改动还在等待延迟读回，这份预览作废；等核对完成后返回重新选择。", "The last batch is still waiting for the delayed read-back; this preview is discarded. Go back and pick again after it finishes."));
        m.action(T("返回", "Back"), T("不修改车辆。", "Leave without writing the vehicle."), [] {
            g_pending.clear();
            g_previewVehicle = Vehicle{};
            g_previewModel = 0;
            g_previewBaseline.clear();
            ui::pop();
        });
        return;
    }
    const auto firstAction=m.items.size();
    if (!g_styleNote.empty()) {
        size_t start=0;
        while(start<g_styleNote.size()){
            auto end=g_styleNote.find("。",start);
            if(end==std::string::npos)end=g_styleNote.size();else end+=std::string("。").size();
            m.info(T("适配说明", "Fitment"),g_styleNote.substr(start,end-start));
            start=end;
        }
    }
    m.info(T("将要应用", "Apply these"), T("按 A 确认后才会写入车辆；B 退出不改车。", "Nothing changes until you confirm; B leaves it untouched."), [n = g_pending.size()] { return util::fmt("%zu", n); });
    int shown = 0, skipped = 0, linkedCount = 0;
    for (const Change& ch : g_pending) {
        if (!ch.item) continue;
        const int64_t cur = readSlot(v, ch.slot);
        const PartData* t = smart::dataOf(ch.item);
        // plan: list what will be replaced, skipped and linked; the slots not listed stay as they are
        bool already=cur==int64_t(ch.item)||kitInstalled(v,ch.slot,ch.item,cur);
        if(already)++skipped;
        if(eventPreview&&(ch.slot==kEngine||ch.slot==kTrans||ch.slot==kTune||ch.slot==kSteer)){
            auto label=ch.slot==kEngine?"发动机":ch.slot==kTrans?"变速箱":ch.slot==kTune?"悬挂与制动":"转向机";
            m.info(std::string(label)+" · "+partName(ch.item),ch.why,[already]{return already?"已装好":"将更换";});
            ++shown;continue;
        }
        if(ch.slot==kTires||ch.slot==kGrip||ch.slot==kSusp||ch.slot==kRideFront||ch.slot==kRideRear){
            if(t&&!t->children.empty())++linkedCount;
            auto grip=ch.slot==kTires&&t?vshop_compare::resolveGripChild(*t,smart::g_table):t;
            auto label=ch.slot==kTires?"整套轮胎":ch.slot==kGrip?"仅换胎质":"悬挂高度";
            auto name=grip&&grip->gripId>0?tyreLabel(grip->gripId):partName(ch.item);
            std::string why=ch.why+"。";
            if(ch.slot==kTires)why+="同时更换胎纹、胎壁等联动件。";
            if(cur>0)why+="当前："+partName(uint32_t(cur))+"。";
            if(already)why+="已在目标档，不重复安装。";
            m.info(std::string(label)+" · "+name,why,[already]{return already?"已装好":"将更换";});
            ++shown;continue;
        }
        if (t && !t->children.empty()) ++linkedCount;
        std::string desc;
        if (t && (ch.slot == kGrip || t->hasGrip())) {
            const PartData* tg = smart::resolvedGrip(*t);
            PartData base;
            if (tg && smart::currentGrip(v, cur > 0 ? uint32_t(cur) : 0u, tg->gripAxis.empty() ? "all" : tg->gripAxis, &base))
                desc = smart::gripImpact(*tg, base, true);
            else desc = T("未读到当前配置，暂时无法比较。", "Current configuration unreadable; no comparison.");
        } else {
            desc = ch.why + T("。当前：", ". Now: ") + (cur > 0 ? itemName(uint32_t(cur)) : (cur == 0 ? T("空/原厂", "empty/stock") : T("未知", "unknown")));
            if (cur >= 0 && cur == int64_t(ch.item)) desc = T("已是这个配置，应用时会跳过。", "Already fitted; skipped on apply.");
            // show why the normal-limit selection picked this part (decoded field score, not a measured gain)
            if (t) {
                const vehsmart::ScoreLine sl = vehsmart::describeScore(ch.slot, t->hasBrake, t->brake, t->hasBoost, t->boost,
                                                                       t->hasSteer, t->steer, t->hasDrag, t->drag);
                if (sl.scorable) {
                    desc += "\n" + T("选件依据：按解码字段评分选中 ", "Picked by decoded-field score: ") + sl.field + " " + smart::fmtNum(sl.value) +
                            " " + T("（单位：", " (unit: ") + sl.unit + T("；", "; ") + sl.why + T("）。", ").");
                }
            }
        }
        if(smart::zh() && ch.slot!=kGrip){
            auto comparison=smart::partDesc(v,ch.slot,ch.item,cur>0?uint32_t(cur):0u,cur>=0,false);
            if(!comparison.empty())desc=comparison;
        }
        if (cur >= 0 && cur == int64_t(ch.item)) desc = T("跳过：已是这个配置。", "Skip: already fitted.") + desc;
        if (t && !t->children.empty()) {
            std::string links;
            size_t k = 0;
            for (const auto& kv : t->children) {
                if (k++ >= 4) { links += T(" 等", " ..."); break; }
                links += (links.empty() ? "" : T("、", ", ")) + slotName(kv.first);
            }
            desc += T("\n联动：会同时改动 ", "\nLinked: also changes ") + links + T("。", ".");
        }
        if(rework::companionName(ch.slot)){
            m.info(slotName(ch.slot),"随预调漆一起替换。只想改颜色，请返回选择“只换底色”。");
            ++shown;continue;
        }
        if(rework::isPaint(ch.slot)){
            const auto from=cur>0?rework::colourWordForItem(uint32_t(cur)):std::string("原车配色");
            const auto to=rework::colourWordForItem(ch.item);
            m.info(slotName(ch.slot)+" · "+to,from+" → "+to+"。只替换清单中的项目，色块表示实际底色。",[from]{return from;})
             .swatch([id=ch.item]{return rework::itemSwatch(id);});
            ++shown;continue;
        }
        m.info(itemLine(ch.slot, ch.item), desc, [cur, slot = ch.slot] { return cur > 0 ? partName(uint32_t(cur)) : (cur == 0 ? T("空", "empty") : T("未知", "unknown")); });
        ++shown;
    }
    if (!shown) m.info(T("没有可改的项目", "Nothing to change"), T("可能已装好、被锁定或本车不兼容。", "Already fitted, locked, or not compatible."));
    else {
        const std::string summary = T("将替换 ", "Replace ") + std::to_string(shown-skipped) + T(" 项；跳过 ", "; skip ") + std::to_string(skipped) +
                                    T(" 项；联动 ", "; linked ") + std::to_string(linkedCount) + T(" 项；其余槽位保留不变。", "; other slots are kept unchanged.");
        m.info(T("清单汇总", "Summary"), summary);
    }
    if(shown>skipped) m.action(T("应用", "Apply"), smart::zh()?("将改变 "+std::to_string(shown-skipped)+" 项，已装好 "+std::to_string(skipped)+" 项，联动 "+std::to_string(linkedCount)+" 项。"+(g_styleNote.empty()?"":"部分已跳过。")+"向下看明细，B 取消。"):"Apply this list and save an undo snapshot.", [] {
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) { ui::pop(); return; }
        if(v!=g_previewVehicle || int64_t(game::modelOf(v))!=g_previewModel || hasPending(v)){ui::pop();return;}
        for(auto& kv:g_previewBaseline)if(readSlot(v,kv.first)!=kv.second){
            util::notify("%s","车辆配置已变化，请重新预览。");ui::pop();return;
        }
        if (applySmart(v, g_pending, g_pendingWhat)) util::notify("%s", T("已开始应用，稍后核对结果", "Applying; will verify in a moment").c_str());
        ui::pop();
    });
    if(shown&&shown==skipped)m.info("已达到目标","当前配件与本次方案一致。没有重复安装。");
    if(shown)std::rotate(m.items.begin()+firstAction,m.items.end()-1,m.items.end());
    m.action(T("退出", "Back"), T("不修改车辆。", "Leave without writing the vehicle."), [] { ui::pop(); });
    if(shown) m.action(T("保存为方案…", "Save as plan..."), T("给这份清单起名保存，之后可在“我的方案”读取预览。", "Name and save this list; load it later from My plans."), [list = g_pending] {
        ui::textInput(i18n::tr("方案名称:"), "", [list](const std::string& name) {
            const Vehicle v = game::vehicle();
            if (!game::exists(v)) return;
            if(!saveCurrentPlan(v,list,util::trim(name))){util::notify("%s","保存失败，请检查方案数量和写入权限。");return;}
            util::notify("%s", T("方案已保存", "Plan saved").c_str());
        });
    });
}

void openPreview(const Vehicle& v, const std::vector<Change>& list, const std::string& what,int randomKind=0,bool direct=false,bool event=false) {
    if(v!=game::vehicle() || hasPending(v)){util::notify("%s","车辆已变化或正在安装，请稍后重新选择。");return;}
    if(randomKind&&!apiParts())return util::notify("%s","当前宿主不支持可撤销试装。");
    if (!game::exists(v)) return;
    const bool switching=randomKind&&ui::currentMenu()==g_preview&&live::trial.pinned();
    if(switching&&(v!=g_previewVehicle||rollType!=randomKind||rollKey!=live::trial.key))return;
    auto lastList=std::move(g_pending);
    auto lastBase=g_previewBaseline;
    auto lastKey=rollKey,lastWhat=g_pendingWhat;
    rollType=randomKind;
    g_pending.clear();
    for(const auto& ch:lockFilter(list)){
        if(!listedFor(v,ch.slot,ch.item)||!fitsModel(v,ch.item)){g_styleNote+=" "+slotName(ch.slot)+"不适配，保留原件。";continue;}
        auto before=readSlot(v,ch.slot);
        bool safe=before>=0;
        for(auto slot:ruleChange(ch).linkedSlots)if(readSlot(v,slot)<0)safe=false;
        if(!safe){g_styleNote+=" "+slotName(ch.slot)+"读不到原件，无法安全撤销，已跳过。";continue;}
        g_pending.push_back(ch);
    }
    if(lockFilter(list).size()!=list.size())g_styleNote+=" 部分项目或关联部件已锁定。";
    if(direct){
        if(g_pending.empty())util::notify("%s","没有可安全安装的项目，按右查看原因。");
        else if(applySmart(v,g_pending,what))util::notify("%s",g_styleNote.empty()?"安装中，稍后核对。":"按可用配件安装中，按右可查看保留项。");
        return;
    }
    eventPreview=event;
    g_pendingWhat = what;
    g_previewVehicle = v;
    g_previewModel = int64_t(game::modelOf(v));
    g_previewBaseline.clear();
    for(const auto& ch:g_pending){
        g_previewBaseline[ch.slot]=readSlot(v,ch.slot);
        for(auto slot:ruleChange(ch).linkedSlots)g_previewBaseline[slot]=readSlot(v,slot);
    }
    g_currentBaseAt = int(util::now());
    if(ui::currentMenu()!=g_preview)ui::push(g_preview);
    ui::get(g_preview).rebuild = buildPreview;
    if(randomKind){
        static unsigned sequence=0;
        rollKey="roll/"+std::to_string(++sequence);
        live::selectCar(v);
        if(g_pending.empty()||!rollPick().preview(true)){
            if(switching){
                g_pending=std::move(lastList);g_previewBaseline=std::move(lastBase);
                rollKey=lastKey;g_pendingWhat=lastWhat;
                util::notify("%s","没有可切换的新搭配，保留当前试装。");return;
            }
            util::notify("%s","这套没有可试装的变化，请再换一套。");
        }
    }
    ui::refresh();
}

// Called from vshop::tick when the current vehicle changes: a pending preview belongs to the old car and is
// discarded (plan: 换车后废弃旧预览), and caches are cleared.  Same car keeps the preview.
Vehicle g_lastSeenVehicle{};
void onVehicleChanged(const Vehicle& v) {
    if (v == g_lastSeenVehicle) return;
    g_lastSeenVehicle = v;g_undo.valid=false;g_styleNote.clear();
    g_pending.clear();
    g_previewVehicle = Vehicle{};
    g_previewModel = 0;
    g_previewBaseline.clear();
    clearSmartCache();
}

// ---- recommendations page ----
int coursePage=-1,courseScope=0,courseGroup=0,twoScope=0,bikeScope=0;
void buildCourses(ui::Menu& m){
    m.title="赛事整车预设";
    auto v=game::vehicle();if(!game::exists(v)||!car(true).readable)return;
    const auto extras=vehicles::extraGet();
    std::string enabled;
    if(extras.power>0)enabled+=" 动力";
    if(extras.topSpeed>0)enabled+=" 极速";
    if(extras.brake>0)enabled+=" 制动";
    if(extras.grip>1.01f)enabled+=" 抓地";
    if(!enabled.empty())m.info("性能辅助仍在叠加","已开启"+enabled+"。预设保留这些设置。比较原车效果时可在载具的性能页关闭。");
    if(drive::settings.enabled&&(drive::settings.asrMode||drive::stability::config.enabled)){
        std::string aids=drive::settings.asrMode?"牵引力控制":"";
        if(drive::stability::config.enabled)aids+=aids.empty()?"车身稳定":"、车身稳定";
        m.info("驾驶辅助已开启",aids+"可能限制打滑或修正车身方向，影响起步和漂移。预设不会关闭辅助。");
    }
    int family=tyreFamily();
    int autoGroup=family==1?(vehsmart::carClassOf(categoryOf())==vehsmart::CarClass::Offroad||vehsmart::carClassOf(categoryOf())==vehsmart::CarClass::SuvPickup?2:1):family;
    m.list("赛事系列",&courseGroup,{"本车适用","VC 街头赛","乡村越野赛","Gellhorn 国际赛道","Boone 淘汰赛","Ambrosia 德比","泥地俱乐部","计时与特技","自行车路况"},"左右切换系列。根据你选择的赛道和当前车辆推荐，未自动检测任务。",[]{ui::refresh();}).noSave();
    if(courseGroup==5){
        m.info("Ambrosia · 椭圆与八字","租场车撞车德比，建议保留赛场配置。此页仅供查阅，不替换轮胎。");return;
    }
    if(!autoGroup&&!courseGroup){m.info("未识别两轮车型","切换赛事可查阅，未确认车型不写入。");return;}
    auto model=game::modelOf(v);
    if(family==1)m.list("调整范围",&courseScope,{"赛事整车","轮胎与车高","整套轮胎"},"整车按赛事匹配动力、变速箱、悬挂、制动和转角，不为了转弯降低已装更高档配件。锁定或不适配的保留。",[]{ui::refresh();}).noSave();
    if(family==3)m.list("调整范围",&twoScope,{"摩托整车","整套轮胎"},"匹配本车动力、变速和综合调校。保留车高与转向。",[]{ui::refresh();}).noSave();
    if(family==4)m.list("调整范围",&bikeScope,{"整套轮胎"},"只用自行车配件。",[]{ui::refresh();}).noSave();
    int scope=family==4?bikeScope+2:family==3?(twoScope?twoScope+1:0):courseScope;
    auto ready=[v,model]{
        if(v!=game::vehicle()||!game::exists(v)||game::modelOf(v)!=model||hasPending(v)||!car(true).readable){
            util::notify("%s","车辆已变化或正在核对，请稍后重新选择。");return false;
        }
        return true;
    };
    for(auto c:courses){
        if(courseGroup){
            if(std::string(c.series).find(char('0'+courseGroup))==std::string::npos)continue;
        }else if(c.group!=autoGroup)continue;
        std::string desc=std::string(c.why)+" 首选"+tyreLabel(c.tyre)+"。";
        if(c.alt)desc+="备选"+tyreLabel(c.alt)+"。";
        if(!familyAllows(family,c.tyre)){
            m.info(c.title,desc+"当前车型只供查阅。",[c]{return tyreLabel(c.tyre);});continue;
        }
        auto run=[v,ready,c,scope](bool direct){
            if(!ready()||!familyAllows(tyreFamily(),c.tyre))return;
            auto plan=eventPlan(v,c,scope);
            g_styleNote.clear();for(auto& n:plan.notes)g_styleNote+=n;
            openPreview(v,plan.parts,c.title,0,direct,true);
        };
        std::string hint=scope?std::string(c.why):std::string(c.spec.goal)+"，动力目标 "+std::to_string(c.spec.engine)+" 级，已装更高档不降级。";
        m.action(c.title,hint+" A 应用适配项，右看明细。",[run]{run(true);})
         .val([c]{return "首选"+tyreLabel(c.tyre);}).right([run]{run(false);},"查看明细");
    }
    if((courseGroup==7||(!courseGroup&&autoGroup==1))&&family==1&&scope==0){
        auto drift=[v,ready](bool direct){
            if(!ready()||tyreFamily()!=1)return;
            if(g_locks.power||g_locks.suspension||g_locks.grip){util::notify("%s","漂移套件需同时调整动力、悬挂和抓地，请检查锁定。");return;}
            auto id=bestDriftKit(v);
            if(!id){util::notify("%s","本车没有兼容的完整漂移套件。");return;}
            g_styleNote.clear();openPreview(v,{{kRacePrep,id,false,"漂移套件"}},"漂移积分赛",0,direct);
        };
        m.action("漂移积分赛","A 安装完整漂移套件，右看明细。没有对应套件时保留原车。",[drift]{drift(true);}).right([drift]{drift(false);},"查看明细");
    }
    m.info("搭配依据",std::string("根据配件数据与路况通识匹配，未实测圈速。")+courseBasisZh()+" 制动随综合调校变化，转角只影响最大打角。撤销在我的方案里。");
    if(courseGroup==1)m.info("Hit ’N Run VC","街头路线有路缘和起伏，调低前先确认离地间隙。");
    if(courseGroup==2)m.info("Animal Crackers","混合地面看占比。柏油占比高可选拉力沙地（备选），砂石为主首选全地形，泥泞爬坡用泥地胎。");
    if(courseGroup==6)m.info("Thrillbilly","泥卡车和四轮 ATV 用适配的汽车胎，摩托车只匹配两轮专用胎。");
    m.info("怎么看胎号？","编号只区分配方。按公路、湿地、越野损失和轮胎用途推荐，未计入路线、车重和驾驶差异。");
    m.info("传动与声音提示","开启传动与声音后车辆评分可能大幅下降，原因未知，实测会出现；可在使用后关闭它并复查车辆评分，以实车试跑为准。");
    m.info("赛事评级上限与可选动力","赛事按车辆评级设上下限，满改可能超过上限而无法参赛；氮气/涡轮等临时或可选动力不替代本页轮胎与车高方案，攻略称氮气通常不改变评级但会占用按键（未实测）。缺独立制动升级件，制动主要靠轮胎与综合调校。");
}
void buildRecommend(ui::Menu& m) {
    m.title = T("本车推荐", "Recommendations");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    car(true);
    m.info(T("车型", "Model"), T("按可靠车型分类和可用配件筛选；分类不足时给通用推荐。", "Filtered by reliable model category and available parts; generic when unclear."), [] { return carName(); });
    m.link("本车外观推荐",rework::stylePageId(),"根据车型搭配车漆、轮毂、轮胎与姿态。");
    if(tyreFamily()!=1){m.info("两轮车","请在改装店的赛事整车预设中选择两轮方案。");return;}
    const auto recs = recommendations();
    for (size_t i = 0; i < recs.size(); ++i) {
        const Rec& r = recs[i];
        const int idx = int(i);
        m.action((smart::zh() ? "推荐：" : "Pick: ") + r.name, r.reason, [v, idx] {
            const auto rr = recommendations();
            if (idx >= int(rr.size())) return;
            std::vector<Change> list;
            int n=rr[idx].gripId;
            if(n<=0){util::notify("%s","本车建议保留现有轮胎。");return;}
            std::vector<std::string> notes;
            addTyre(v,n,n==1?4:n==4?7:13,true,list,notes);
            if(n==1||n==4||n==19)targetHeight(v,n==1?.15f:n==4?.06f:-.03f,list,notes);
            g_styleNote.clear();for(auto& note:notes)g_styleNote+=note;
            openPreview(v, list, T("本车推荐", "Recommendation") + std::string(" · ") + rr[idx].name);
        });
    }
    // plan: when the category is unclear the player can pick a use by hand (never claims model-best)
    const bool generic = vehsmart::recommendationIsGeneric(vehsmart::recommendForCategory(categoryOf()));

    if (generic)
        m.info(T("分类识别不足", "Category unclear"),
               T("本车车型分类无法可靠识别，当前给的是通用推荐；可用“手选用途”按需要选择。", "This model's category could not be identified reliably; the recommendations are generic. Use Choose a use by hand."));
    m.info(T("说明", "Note"), T("只选本车列出的可用件；无合适配件就保留并提示。", "Only parts listed for this car; keeps what has no suitable part."));
}

// ---- performance presets: tier choice + preview ----
// g_tier lives in smartsuite (0 stock+, 1 normal limit, 2 extra).
std::vector<Change> g_lastPresetList;
int g_lastPresetIdx = -1;
bool g_pendingSameAs(const std::vector<Change>& list, int idx) {
    if (idx == g_lastPresetIdx) return false;
    std::vector<vehsmart::Change> a, b;
    for (const Change& c : g_lastPresetList) a.push_back(ruleChange(c));
    for (const Change& c : list) b.push_back(ruleChange(c));
    return vehsmart::sameChanges(a, b);
}

void buildPresets(ui::Menu& m) {
    m.title = T("性能预设", "Performance presets");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    car(true);if(tyreFamily()!=1){m.info("两轮车","请在改装店的赛事整车预设中选择两轮方案。");return;}
    m.list("改装强度",&g_tier,{"原厂强化","正常极限","极限＋额外设置"},"原厂档优先换胎质，保持现有车高。极限档按用途选整套轮胎、车高和动力件。额外倍率需单独启用。",[]{ui::refresh();}).noSave();
    for (size_t pi = 0; pi < std::size(kPresets); ++pi) {
        const PresetDef& p = kPresets[pi];
        const int idx = int(pi);
        auto rule=vehsmart::presetPlan(useOf(p),g_tier);
        std::string info=T(p.zhWhy,p.enWhy);
        if(smart::zh()&&rule.grip&&rule.grip!=22){
            info=tyreLabel(rule.grip)+(g_tier?"，整套轮胎。":"，整套轮胎，保持车高。");
            if(g_tier&&rule.raise)info+="按用途升高底盘。";
            info+=p.zhNot;
        }
        m.action(T(p.zhName,p.enName),info,[v,idx]{
            const PresetDef& pd = kPresets[idx];
            std::vector<std::string> notes;
            std::vector<Change> list = buildPreset(v, pd, &notes);
            if (g_tier == 2) {
                // Extra: report the Performance modifiers the player can choose, never as tyre grip.
                util::notify("%s", T("额外增强需进入下方设置，单独应用动力和极速。", "Extra: power/grip modifiers are driving aids, not tyre grip").c_str());
            }
            if (list.empty()) util::notify("%s", T("本车没有可用且未锁定的配件", "No compatible, unlocked parts for this car").c_str());
            else if (g_pendingSameAs(list, idx)) util::notify("%s", T("与刚才的方案结果相同，没有额外差异", "Same result as the previous preset: no extra difference").c_str());
            g_lastPresetList = list;
            g_lastPresetIdx = idx;
            if (!notes.empty()) {
                std::string note = T("保留说明：", "Kept: ");
                for (size_t k = 0; k < notes.size(); ++k) note += (k ? T("；", "; ") : "") + notes[k];
                g_styleNote = note;
            } else g_styleNote.clear();
            openPreview(v, list, T("性能预设", "Preset") + std::string(" · ") + T(pd.zhName, pd.enName));
        });
    }
    if (g_tier == 2) {
        const int extraId = extraPageId();
        m.link(T("额外增强设置（逐项）", "Extra settings (per item)"), extraId,
               T("单独设置并应用动力和极速。制动和抓地辅助保持原样。离车、撤销或切回普通档恢复旧值。",
                 "Choose power, top speed, brake and grip aid separately; driving aids only, not tyre grip. Restored on leaving the car, Undo or switching back."),
               [] { ui::refresh(); });
        // show the actual modifier functions and values (the plan asks to list them, never as tyre grip)
        m.info(T("当前额外倍率", "Current extras"),
               T("实际修改器功能与数值：车辆动力倍率、极速加成 %、制动倍率、下压力抓地辅助；均不是轮胎抓地数据。", "Actual modifier values: engine power multiplier, top speed %, brake multiplier, downforce grip aid; none are tyre grip."),
               [] {
                   const vehicles::ExtraState e = vehicles::extraGet();
                   if(smart::zh()){
                       const char* mult[]={"1","1.5","2","3","5","10","25","50"};
                       return util::fmt("动力 ×%s · 极速 +%d%%",mult[std::clamp(e.power,0,7)],e.topSpeed);
                   }
                   return vehsmart::extraSummary(e.power, e.topSpeed, e.brake, e.grip);
               });
    } else if (g_tier == 0 || g_tier == 1) {
        m.action(T("切回普通档（恢复额外倍率）", "Switch to normal tier (restore extras)"), T("恢复启用额外增强前的动力和极速。", "Restore power, top speed, brake and grip aid to stock."), [] {
            restoreExtra();
            util::notify("%s", T("已恢复标准倍率", "Extras restored to stock").c_str());
        });
    }
}

// ---- stance & styling: two modes, style list, preview with interference notes ----
void buildStyle(ui::Menu& m) {
    m.title = T("整车风格", "Stance & styling");
    car(true);
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    m.list(T("模式", "Mode"), &g_styleMode, {T("仅姿态与轮毂", "Stance only (height, track, camber, offset, rims...)"),
                                               T("整车风格（含轮胎）", "Full style (paint, rims, interior, lights, bumpers, wings...)")},
           T("仅姿态保留车漆。整车风格按用途搭配胎质、车高、配色和轮毂。", "Stance only leaves paint and interior; full style may change them."), [] {});
    m.toggle("仅改装饰",&g_perfProtect,"开启后不换轮胎，不调整车高和轮距。",[]{saveLocks();});
    m.toggle("允许调整姿态",&g_allowSusp,"整车模式也会按用途选轮胎。悬挂锁和仅改装饰优先。",[]{saveLocks();});
    for (size_t i = 0; i < std::size(kStyles); ++i) {
        const StyleDef& s = kStyles[i];
        const int idx = int(i);
        const vehsmart::StylePreview sp = vehsmart::stylePreview(s.kind);
        m.action(T(s.zh, s.en), T(sp.zh, sp.en) + T(" 风险：", " Risk: ") + T(sp.zhRisk, sp.enRisk), [v, idx] {
            const StyleDef& sd = kStyles[idx];
            g_styleNote.clear();g_styleIdx = idx;
            std::vector<std::string> skipped;
            std::vector<Change> list = buildStance(v, g_styleMode == 1, sd, &skipped);

            if (!skipped.empty()) {
                std::string note = T("跳过说明：", "Skipped: ");
                for (size_t k = 0; k < skipped.size(); ++k) note += (k ? T("；", "; ") : "") + skipped[k];
                g_styleNote = note;
            } else g_styleNote.clear();
            openPreview(v,list,T("姿态与外观","Style")+std::string(" · ")+T(sd.zh,sd.en));
        });
    }
    m.info(T("干涉风险", "Interference risk"), T("降低车身或加宽轮距可能蹭轮拱；过度降低会托底，过度升高影响稳定性。", "Low stance / wide track may rub arches; extreme low scrapes, extreme high hurts stability."));
}

// ---- extra settings page: per-column choices, apply via snapshot, restore to stock ----
int g_extraPage = -1;
int extraPageId() { return g_extraPage; }
vehsmart::ExtraChoice g_extraChoice = vehsmart::defaultExtra();

void buildExtra(ui::Menu& m) {
    m.title = T("额外增强设置", "Extra settings");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    m.info(T("说明", "Note"), T("只影响本车驾驶辅助，不冒充轮胎抓地提升。应用前保存快照；离车、撤销或切回普通档恢复旧值。", "Driving aids only, not tyre grip. Snapshot saved on apply; restored on leaving the car, Undo, or switching back."));
    m.info(T("当前额外倍率", "Current extras"),
           T("实际修改器功能与数值。", "Actual modifier values."),
           [] {
               const vehicles::ExtraState e = vehicles::extraGet();
               if(smart::zh()){
                       const char* mult[]={"1","1.5","2","3","5","10","25","50"};
                       return util::fmt("动力 ×%s · 极速 +%d%%",mult[std::clamp(e.power,0,7)],e.topSpeed);
                   }
                   return vehsmart::extraSummary(e.power, e.topSpeed, e.brake, e.grip);
           });
    m.list(T("动力倍率", "Power"), &g_extraChoice.power,
           {T("原厂 x1", "stock x1"), T("x1.5", "x1.5"), T("x2", "x2"), T("x3", "x3"), T("x5", "x5"), T("x10", "x10")},
           T("车辆动力倍率，越高加速越强；不是轮胎抓地。", "Engine power multiplier; not tyre grip."));
    m.integer(T("极速加成 %", "Top speed +%"), &g_extraChoice.topSpeed, 0, 100, 5, "+%d%%",
              T("额外提高极速百分比；实际极速仍受传动和风阻限制。", "Extra top-speed percent; gearing and drag still limit it."));
    const vehsmart::ExtraIsolation iso = vehsmart::extraIsolatable();
    if (iso.brake)
        m.list(T("制动倍率", "Brake"), &g_extraChoice.brake,
               {T("原厂", "stock"), T("2x", "2x"), T("3x", "3x"), T("5x", "5x"), T("10x", "10x")},
               T("刹车辅助倍率，越高制动越强；实际距离也看轮胎和路况。", "Brake aid multiplier; tyres and road still matter."));
    else
        m.info(T("制动倍率（已禁用）", "Brake (disabled)"),
               T("未证实可隔离：该倍率是全局开关，会影响之后驾驶的其他车辆，故智能改装额外增强不提供此项。", "Not verified isolatable: this is a global switch and would affect other cars you drive later, so the smart extra tier disables it."));
    if (iso.grip)
        m.real(T("抓地辅助", "Grip aid"), &g_extraChoice.grip, 1.0f, 5.0f, 0.5f, "%.1fx",
               T("通过追加下压力增加过弯抓地感（约 72 公里/小时达到全额），不是轮胎抓地数据。", "Adds downforce for cornering feel (full from ~72 km/h), not tyre grip."));
    else
        m.info(T("抓地辅助（已禁用）", "Grip aid (disabled)"),
               T("未证实可隔离：该下压力辅助是全局开关、离车不清除，会影响其他车辆，故此处不提供；它不是轮胎抓地数据。", "Not verified isolatable: this downforce aid is global and not cleared on leaving, so it is disabled here; it is not tyre grip."));
    m.info(T("隔离说明", "Isolation note"), T(vehsmart::extraIsolationNote(true).c_str(), vehsmart::extraIsolationNote(false).c_str()));
    m.action(T("应用额外增强（先确认快照）", "Apply extra (snapshot first)"), T("只调整动力和极速。离车或切回普通档时恢复。", "Writes the four columns to this car; Undo available; restored on leaving or switching back."), [v] {
        if (applyExtra(v, g_extraChoice)) util::notify("%s", T("额外增强已应用；可撤销或切回普通档恢复", "Extra applied; Undo or switch back to restore").c_str());
    });
    m.action(T("切回标准倍率", "Restore stock extras"), T("恢复启用额外增强前的动力和极速。", "Restore power, top speed, brake and grip aid to stock."), [] {
        restoreExtra();
        g_extraChoice = vehsmart::ExtraChoice{0, 0, 0, 1.f};
        util::notify("%s", T("已恢复标准倍率", "Extras restored to stock").c_str());
    });
}

// ---- current configuration page ----
void buildCurrent(ui::Menu& m) {
    m.title = T("当前配置", "Current configuration");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    const Car& c = car(true);
    m.info(carName(), T("逐项读本车当前安装值；读不到显示未知。", "Reads the fitted value per slot; unknown when unreadable."), [n = c.slots.size()] { return util::fmt("%zu", n); });
    static const uint32_t keySlots[] = {kGrip, kRims, kSusp, kRideFront, kRideRear, kCamber, kTrack, kOffset, kWheelWidth, kRimSize, kSteer, kEngine, kBrakes, kTrans, kTune, kAero};
    for (uint32_t slot : keySlots) {
        const int64_t cur = c.readable ? readSlot(v, slot) : -1;
        const std::string val = cur < 0 ? T("未知（未读到）", "unknown (unreadable)") : cur == 0 ? T("空/原厂", "empty/stock") : partName(uint32_t(cur));
        m.info(slotName(slot), T("当前安装值；未知表示读不到，不等同于空槽。", "Fitted value; unknown means unreadable, not empty."), [val] { return val; });
    }
}

// ---- my plans: list, load preview, delete confirm ----
int planPage=-1,planIndex=-1;
int g_pendingDelete = -1;  // index waiting for the second confirmation press

void buildPlans(ui::Menu& m) {
    loadPlans();
    m.title = T("我的方案", "My plans");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    m.link("查看上次改动与撤销",g_undoPage,"先检查操作名称，确认后还原。");
    m.action(T("保存本车当前搭配","Save current build"),T("保存已装的轮胎、车高、轮毂、配色及动力等可读取部件。空位和临时倍率不保存。","Save fitted parts, excluding empty slots and temporary boosts."),[v]{
        if(v!=game::vehicle()||hasPending(v)||!car(true).readable)return;
        std::vector<Change> list;
        // Tire Grip (kGrip) is a grip recipe and is no longer used by presets: don't save it into a plan.
        for(uint32_t slot:{kRims,kSusp,kRideFront,kRideRear,kCamber,kTrack,kOffset,kWheelWidth,kRimSize,kSteer,kEngine,kBrakes,kTrans,kPaint,0x96853611u,0x7E462AECu,0x607F6345u,0x5A3D8325u,0x32A87BF6u,
            0x45331854u,0x7C20A488u,0x5B3D6626u,0x3E67C803u,0xF75A745Au,0x96C92330u,0x53C722E4u,0x3DB98196u,0x8B99C9BCu,0xE2CC7268u,0x79259AC6u}){
            const auto id=readSlot(v,slot);
            if(id>0 && listedFor(v,slot,uint32_t(id)))list.push_back({slot,uint32_t(id),false,slotName(slot)});
        }
        if(list.empty()){util::notify("%s","未读到能保存的配件");return;}
        ui::textInput("方案名称","",[v,list](const std::string& name){
            bool ok=saveCurrentPlan(v,list,util::trim(name));
            util::notify("%s",ok?"当前搭配已保存":"保存失败，请检查车辆和写入权限。");ui::refresh();
        });
    });

    if (g_plans.empty()) { m.info(T("还没有方案", "No plans yet"), T("在预设或推荐的预览页可保存为方案。", "Save one from a preset or recommendation preview.")); return; }
    for (size_t i = 0; i < g_plans.size(); ++i) {
        const int idx = int(i);
        const Plan& p = g_plans[i];
        m.link(p.name,planPage,"进入后预览应用、改名或删除。",[idx]{planIndex=idx;g_pendingDelete=-1;});

    }
}

void buildPlanDetail(ui::Menu& m){
    int idx=planIndex;auto v=game::vehicle();
    if(idx<0||idx>=int(g_plans.size()))return;
    const auto& p=g_plans[idx];m.title=p.name;
    if (g_pendingDelete == idx && g_pendingDelete >= 0 && g_pendingDelete < int(g_plans.size())) {
        const std::string name = g_plans[size_t(g_pendingDelete)].name;
        m.info(T("确认删除？", "Delete this plan?"), T("按下面“确认删除”才会删除；选“取消”保留。", "Only the confirm row deletes it; Cancel keeps it."), [name] { return name; });
        m.action(T("确认删除", "Confirm delete"), T("删除该方案并写回 smart_plans.ini。", "Delete this plan and write smart_plans.ini."), [idx = g_pendingDelete] {
            if (idx >= 0 && idx < int(g_plans.size())) { auto old=g_plans;g_plans.erase(g_plans.begin()+idx);if(!savePlans()){g_plans=old;util::notify("%s","删除失败，原方案已保留。");} }
            g_pendingDelete = -1;
            ui::pop();
        });
        m.action(T("取消", "Cancel"), T("保留这个方案。", "Keep this plan."), [] { g_pendingDelete = -1; ui::refresh(); });
        return;
    }
        m.action("预览并应用", T("读取并预览；跨车型会重新检查兼容性。", "Load and preview; compatibility is rechecked across models.") + std::string(" ") + p.model, [v, idx] {
            const Plan& pl = g_plans[size_t(idx)];
            std::vector<Change> list = compatible(v, pl);
            if (list.empty()) { util::notify("%s", T("本车没有该方案可用的配件", "No compatible parts for this car").c_str()); return; }
            g_styleNote.clear();openPreview(v, list, T("我的方案", "Plan") + std::string(" · ") + pl.name);
        });
        m.action("修改名称","只更改方案名称，不修改车辆。",[idx]{
            if(idx<0||idx>=int(g_plans.size()))return;
            ui::textInput("新名称",g_plans[idx].name,[idx](const std::string& name){
                if(idx<0||idx>=int(g_plans.size())||util::trim(name).empty())return;
                const auto old=g_plans[idx].name;g_plans[idx].name=util::trim(name);
                if(!savePlans()){g_plans[idx].name=old;util::notify("%s","未能保存新名称");}ui::refresh();
            });
        });
        m.action("删除此方案", T("删除前需要确认，再按确认或取消。", "Needs confirmation; then Confirm or Cancel."), [idx] {
            g_pendingDelete = idx;
            ui::refresh();
        });
}
// ---- undo page ----
void buildUndo(ui::Menu& m) {
    m.title = T("撤销上次改装", "Undo last change");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车：先坐进一辆车再打开。", "Smart tuning changes the vehicle you are driving: get in one first.")); return; }
    if (!g_undo.valid) { m.info(T("没有可撤销的改动", "Nothing to undo"), T("只撤销上一次智能改装；换车或车辆失效后不可串用快照。", "Undo restores only the last smart change for this same vehicle.")); return; }
    m.info(T("上次操作", "Last change"), T("恢复操作前的配置与倍率，不调用恢复原厂。", "Restores the pre-change configuration and extras, not Back to Stock."), [] { return g_undo.what; });
    m.action(T("撤销", "Undo"), T("仅恢复本次改动。下车后撤销记录会清空。", "Restore this same vehicle only."), [] {
        if (undoSmart()) ui::pop();
    });
}

// ---- options page: detail switch, locks ----
void buildOptions(ui::Menu& m) {
    m.title = T("选项", "Options");
    loadLocks();
    m.toggle(T("详细对比（保存）", "Detailed comparison (saved)"), &smart::g_showDetail, T("开启后显示原值、目标值、单位和原中文说明。", "Shows raw values, units and the original note."), [] {
        ui::settings.compareDetail = smart::g_showDetail;
        settingsm::save();
    });
    m.toggle(T("锁定漆色", "Lock paint"), &g_locks.paint, T("锁定的项目不会被预设覆盖。", "Locks keep presets from overriding this."), [] { saveLocks(); });
    m.toggle(T("锁定轮毂", "Lock rims"), &g_locks.rim, T("锁定的项目不会被预设覆盖。", "Locks keep presets from overriding this."), [] { saveLocks(); });
    m.toggle(T("锁定抓地", "Lock grip"), &g_locks.grip, T("锁定的项目不会被预设覆盖。", "Locks keep presets from overriding this."), [] { saveLocks(); });
    m.toggle(T("锁定悬挂", "Lock suspension"), &g_locks.suspension, T("锁定的项目不会被预设覆盖。", "Locks keep presets from overriding this."), [] { saveLocks(); });
    m.toggle(T("锁定动力", "Lock power"), &g_locks.power, T("锁定的项目不会被预设覆盖。", "Locks keep presets from overriding this."), [] { saveLocks(); });
}

// ---- main smart page ----
void buildSmart(ui::Menu& m) {
    loadLocks();
    m.title = T("当前配置与锁定", "Smart tuning");
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info(T("不在车内", "Not in a vehicle"), T("智能改装只改你当前驾驶的车。", "Smart tuning changes the vehicle you're in.")); return; }
    m.link(T("当前配置", "Current configuration"), g_current, T("逐项读本车当前安装值，未知就显示未知。", "Reads each fitted value; unknown when unreadable."));
    m.link(T("选项", "Options"), g_options, T("详细对比开关（保存）、五项锁定。", "Detailed comparison switch and five locks."), [] { loadLocks(); });
}

// Called once from buildMenu to create the pages.
void createPages() {
    loadLocks();
    g_smart = ui::create("Smart tuning", "vehicle_shop");
    g_current = ui::create("Current configuration", "vehicle_shop");
    coursePage=ui::create("赛事整车预设","vehicle_shop");
    ui::get(coursePage).rebuild=buildCourses;
    planPage=ui::create("方案管理","vehicle_shop");
    ui::get(planPage).rebuild=buildPlanDetail;
    g_plansPage = ui::create("My plans", "vehicle_shop");
    g_undoPage = ui::create("Undo last change", "vehicle_shop");
    g_options = ui::create("Options", "vehicle_shop");
    g_preview = ui::create("Preview", "vehicle_shop");
    g_extraPage = ui::create("Extra settings", "vehicle_shop");
    ui::get(g_smart).rebuild = buildSmart;
    ui::get(g_current).rebuild = buildCurrent;
    ui::get(g_plansPage).rebuild = buildPlans;
    ui::get(g_undoPage).rebuild = buildUndo;
    ui::get(g_options).rebuild = buildOptions;
    ui::get(g_preview).rebuild = buildPreview;
    ui::get(g_extraPage).rebuild = buildExtra;
    for (int id : {g_smart, g_current, g_plansPage, g_undoPage, g_options, g_preview, g_extraPage})
        ui::get(id).remember = false;
}

}  // namespace smartui
