// Local versioned scene documents. No game handles or user-provided file names on disk.
namespace scenes {
using J = json::Value;
#include "scene_codec.inl"
std::vector<Vector3> markers;
int slot=1;
bool loading=false;
std::wstring file(int n) {return util::dataDir()+L"scene_"+std::to_wstring(n)+L".json";}
bool readSlot(int n,J& doc) {
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    const auto path=file(n);
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attr) || attr.nFileSizeHigh || attr.nFileSizeLow>1024*1024) return false;
    std::string data;
    for(auto& l:util::readLines(path)) data+=l+"\n";
    return json::parse(data,&doc);
}
void save(int n,const std::string& label) {
    if(loading || g_grabbing) return util::notify("Finish loading or dragging before saving.");
    if(util::fileExists(file(n))) return util::notify("This scene slot is occupied. Choose an empty slot.");
    prune();
    J root=J::object(), items=J::array(), marks=J::array();
    root.set("format",J::string("KScene1"));
    root.set("name",J::string(util::trim(label)));
    std::vector<Rec> records=g_db;
    for(size_t i=0;i<records.size();i++){
        const auto parent=records[i].att;
        if(!exists(parent)) continue;
        if(std::none_of(records.begin(),records.end(),[&](const Rec& r){return r.e==parent;})){
            Rec ext{};
            ext.e=parent; ext.key=game::modelOf(parent);
            records.push_back(ext);
        }
    }
    if(records.size()>limit) return util::notify("Scene limit: 256 entities.");
    for(const auto& r:records){
        J x=J::object();
        x.set("scale",J::number(r.scale));
        x.set("model",J::string(util::fmt("%016llX",(unsigned long long)r.key)));
        x.set("pos",vectorValue(game::coords(r.e))); x.set("rot",vectorValue(rotDeg(r.e)));
        x.set("frozen",J::boolean(r.frozen)); x.set("visible",J::boolean(r.visible));
        x.set("collision",J::boolean(r.collision)); x.set("alpha",J::number(r.alpha));
        if(exists(r.att)){
            const auto it=std::find_if(records.begin(),records.end(),[&](const Rec& other){return other.e==r.att;});
            x.set("parent",J::number(double(it-records.begin())));
            x.set("offset",vectorValue(r.attOff)); x.set("angles",vectorValue(r.attRot));
            x.set("solid",J::boolean(r.solid)); x.set("collides",J::boolean(r.attCollision));
        }
        items.arr.push_back(std::move(x));
    }
    for(auto p:markers){J x=J::object();x.set("pos",vectorValue(p));marks.arr.push_back(std::move(x));}
    root.set("entities",std::move(items));root.set("markers",std::move(marks));
    std::vector<Row> rows;
    std::vector<Vector3> pts;
    if(!decode(root,rows,pts)) return util::notify("Scene is empty or invalid.");
    J back;
    if(!util::writeFile(file(n),json::write(root)) || !readSlot(n,back) || json::write(back)!=json::write(root))
        return util::notify("Could not verify the saved scene.");
    util::notify("Scene saved in slot %d.",n);
    ui::refresh();
}
void load(int n) {
    if(loading || g_grabbing) return util::notify("Finish loading or dragging before loading a scene.");
    J doc;
    std::vector<Row> rows;
    std::vector<Vector3> pts;
    if(!readSlot(n,doc)||!decode(doc,rows,pts)) return util::notify("Scene is empty or invalid.");
    for(auto& r:rows) {
        if(!game::modelValid(r.spawn.key)) return util::notify("Scene contains an unavailable model.");
        r.spawn.name=nameOf(r.spawn.key);
    }
    const unsigned epoch=generation;
    loading=jobs::post(i18n::tr("Load Scene").c_str(),[rows,pts,epoch]{
        struct Done { ~Done(){loading=false;} } done;
        const Entity previous=g_selE;
        std::vector<Entity> made;
        for(const auto& row:rows) {
            Entity e{};
            if(epoch!=generation)break;
            spawnJob(row.spawn,&e,epoch);
            if(!exists(e)) break;
            made.push_back(e);
            WAIT(0);
        }
        bool ok=epoch==generation && made.size()==rows.size();
        for(const auto& e:made) if(!exists(e)||!find(e)) ok=false;
        if(ok) for(size_t i=0;i<rows.size();++i) {
            auto& x=rows[i];
            if(x.parent<0) continue;
            auto& r=*find(made[i]);
            r.att=made[size_t(x.parent)];
            r.attOff=x.offset; r.attRot=x.angles; r.attCollision=x.collides;r.solid=x.solid;
            applyAttach(r);
            if(!r.solid && !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(r.e,r.att)) {ok=false;break;}
        }
        if(!ok) {
            for(auto e:made) if(exists(e) && !vehicles::protectedTarget(e)) game::deleteEntity(e);
            prune();
            if(epoch!=generation)return;
            select(exists(previous) && find(previous) ? previous : Entity{});
            return util::notify("Scene load failed. Check for remaining entities.");
        }
        markers=pts;g_pagesDirty=g_dbDirty=true;
        util::notify("Scene loaded: %d entities.",int(made.size()));
        ui::refresh();
    });
}
void go(Vector3 p) {
    if(teleport::busy()) return util::notify("Still teleporting");
    if(g_on) leave();
    teleport::Request req;
    req.mode=teleport::Mode::Exact;req.to=p;req.label=i18n::tr("Scene Marker");
    teleport::go(req);
}
// Presets are local-space anchor offsets, as in the reference editor.
int anchor=0, task=0;
void reset() {
    cancel();
    markers.clear();
    anchor=0;
    task=0;
    slot=1; // Only the queued load can release its own busy flag.
}
void snap() {
    Rec* r=needSel();
    if (!r) return;
    const bool ped=anchor<4;
    auto host=ped ? npc::selected() : (exists(g_lastVeh)?g_lastVeh:game::vehicle());
    if(!exists(host) || host==r->e || host==game::me() || (ped ? !isPedE(host) : !isVeh(host)))
        return util::notify("Select a ped in NPC Inspector or point at another vehicle first.");
    Vector3 pos{};
    if(ped) {
        const Vector3 offsets[]={vec(0,0,.72f),vec(.38f,.35f,.10f),vec(-.38f,.35f,.10f),vec(0,-.32f,.25f)};
        pos=offsets[anchor];
    } else {
        const auto box=dims(game::modelOf(host));
        const float front=box.real?box.mx.y:2.55f, back=box.real?box.mn.y:-2.35f, top=box.real?box.mx.z:1.35f;
        const Vector3 offsets[]={vec(0,0,top),vec(0,.72f*front,.55f),vec(0,front,-.05f),vec(0,back,.35f)};
        pos=offsets[anchor-4];
    }
    if(r->e==game::vehicle() || r->e==game::me()) return util::notify("You're in it: get out first");
    int depth=0;
    for(Entity cur=host;exists(cur);cur=carrierOf(cur)) {
        if(++depth>32 || cur==r->e) return util::notify("Attachment loop.");
        if(!carrierOf(cur).valid()) break;
    }
    if(r->att.valid()) detach(*r);
    r->att=host;r->solid=false;r->attOff=pos;r->attRot=vec(0,0,0);r->attCollision=false;
    applyAttach(*r);
    if(!ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(r->e,host)) {detach(*r);util::notify("The game didn't attach %s",objectLabel(r->key,r->name).c_str());}
    g_pagesDirty=true;
}
struct Sequence {Ped actor;int kind=0,phase=0;double next=0;bool frozen=false;};
Sequence seq;
void stopTasks(){
    if(seq.kind && exists(seq.actor) && seq.actor!=game::me() && !PED::IS_PED_A_PLAYER(seq.actor)) {
        TASK::CLEAR_PED_TASKS(seq.actor,FALSE,FALSE);
        if(auto* r=find(seq.actor);r && seq.frozen) setSpoonerFrozen(*r,true);
    }
    seq={}; task=0;
}
void runTasks(double now) {
    if(!seq.kind || now<seq.next) return;
    Ped p=seq.actor;
    if(!exists(p)||!find(p)||p==game::me()||PED::IS_PED_A_PLAYER(p)||ENTITY::IS_ENTITY_DEAD(p)){stopTasks();return;}
    const bool second=seq.phase++%2;
    seq.next=now+(second?4.:10.);
    if(seq.kind==3){
        const auto car=PED::GET_VEHICLE_PED_IS_USING(p,FALSE);
        if(!exists(car)||VEHICLE::GET_PED_IN_VEHICLE_SEAT(car,-1)!=p){stopTasks();return util::notify("Select a ped in the driver seat.");}
        TASK::TASK_VEHICLE_DRIVE_WANDER(p,car,second?6.f:14.f,786603,FALSE);
    }else if(seq.kind==4){
        if(second) TASK::TASK_HANDS_UP(p,4000,game::me(),-1,0);
        else TASK::TASK_COWER(p,10000,game::me(),0);
    }else if(second) TASK::TASK_STAND_STILL(p,4000);
    else if(seq.kind==1) TASK::TASK_WANDER_STANDARD(p,10.f,10);
    else TASK::TASK_GUARD_CURRENT_POSITION(p,8.f,8.f,TRUE);
}
void tasks(ui::Menu& m) {
    m.list("Ped Task Sequence",&task,{"Off","Patrol and Rest","Guard and Rest","Drive and Cruise","Cower and Surrender"},"Repeat a task pair on the selected ped.",[]{
        const int nextTask=task;
        stopTasks(); task=nextTask;
        auto* r=sel();
        if(!task || !r || !isPedE(r->e) || r->e==game::me() || PED::IS_PED_A_PLAYER(r->e)) {task=0;return;}
        seq={r->e,task,0,0,r->frozen};
        setSpoonerFrozen(*r,false);
    }).noSave();
}

void selected(ui::Menu& m) {
    if(sel() && isPedE(sel()->e)) tasks(m);
    m.action("Go to Selected Entity","Exit the editor and move beside this entity.",[]{
        if(auto* r=needSel()) go(game::offset(r->e,2.5f,0,0));
    }).action("Bring Selection to Camera","Detach the selected entity and move it in front of the editor camera.",[]{
        auto* r=needSel();
        if(!r) return;
        if(!g_on) return util::notify("Turn on Spooner Mode first.");
        if(r->e==game::me() || r->e==game::vehicle()) return util::notify("You're in it: get out first");
        if(g_grabbing) endGrab();
        if(r->att.valid()) detach(*r);
        const Vector3 p=add(g_cam.pos,mul(camDir(),3.5f));
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(r->e,p,FALSE,FALSE,FALSE,-1.f);
        g_pagesDirty=true;
    });
}
void build(ui::Menu& m) {
    m.integer("Scene Slot",&slot,1,100,1,"%d","Each slot stores a named scene or stunt map.",[]{ui::refresh();}).noSave();
    J doc;
    const bool taken=util::fileExists(file(slot));
    if(taken && readSlot(slot,doc)) {
        m.info(doc.s("name"),util::fmt(i18n::tr("%d entities and %d markers").c_str(),int(doc.list("entities").size()),int(doc.list("markers").size())));
        m.action("Load Scene","Add the saved layout at its original coordinates. Replaces the current marker list.",[]{load(slot);});
    } else if(taken) m.info("Scene is empty or invalid.","");
    else m.action("Save Scene or Stunt Map","Save tracked entities, transforms, attachments and markers in an empty slot.",[]{
        const int target=slot;
        ui::textInput("Scene Name","",[target](const std::string& s){if(!util::trim(s).empty()) save(target,s);});
    });
    m.action("Place Scene Marker","Mark the point under the crosshair or your current position.",[]{
        if(markers.size()>=64) return util::notify("Marker limit reached.");
        markers.push_back(g_on ? spawnPoint() : game::coords(game::me()));ui::refresh();
    });
    if(!markers.empty())
        m.action("Remove Last Marker","Remove the newest marker from this session.",[]{if(!markers.empty()) markers.pop_back();ui::refresh();});
    for(size_t i=0;i<markers.size();++i) {
        auto p=markers[i];
        m.action(i18n::tr("Scene Marker")+" "+std::to_string(i+1),util::fmt("X %.1f   Y %.1f   Z %.1f",p.x,p.y,p.z),[p]{go(p);});
    }
}
int menu() {
    const int id=ui::create("Scenes & Stunt Maps","editor_scenes");
    ui::get(id).remember=false;
    ui::get(id).rebuild=build;
    return id;
}
} // namespace scenes
