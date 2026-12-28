struct Row {
    SpawnReq spawn{};
    int parent=-1;
    Vector3 offset{}, angles{};
    bool solid=false, collides=false;
};
constexpr size_t limit=256;
J vectorValue(Vector3 v) {
    J a=J::array();
    for (float f:{v.x,v.y,v.z}) a.arr.push_back(J::number(f));
    return a;
}
bool vectorRead(const J& v,const char* field,Vector3& out,float bound) {
    const auto& a=v.list(field);
    if(a.size()!=3) return false;
    for(const auto& f:a) if(f.type!=J::Number || !std::isfinite(f.num) || std::fabs(f.num)>bound) return false;
    out=vec(float(a[0].num),float(a[1].num),float(a[2].num));
    return true;
}
bool decode(const J& root,std::vector<Row>& out,std::vector<Vector3>& points) {
    if(root.s("format")!="KScene1") return false;
    for(const auto* field:{"entities","markers"})
        if(const auto* v=root.get(field);v && v->type!=J::Array)return false;
    const auto& rows=root.list("entities");
    if(rows.size()>limit || root.list("markers").size()>64 || (rows.empty() && root.list("markers").empty())) return false;
    for(const auto& x:rows) {
        for(const auto* field:{"alpha","parent","scale"})
            if(const auto* v=x.get(field);v && v->type!=J::Number)return false;
        for(const auto* field:{"frozen","collision","visible","solid","collides"})
            if(const auto* v=x.get(field);v && v->type!=J::Bool)return false;
        Row r{};
        auto& s=r.spawn;
        const auto id=x.s("model");
        if(id.size()!=16 || id.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos) return false;
        s.key=strtoull(id.c_str(),nullptr,16);
        if(!s.key || !vectorRead(x,"pos",s.pos,50000) || !vectorRead(x,"rot",s.rot,36000)) return false;
        s.copy=s.rotGiven=true;
        s.frozen=x.flag("frozen",true); s.collision=x.flag("collision",true); s.visible=x.flag("visible",true);
        const double a=x.n("alpha",255), p=x.n("parent",-1);
        if(!(a>=0 && a<=255 && a==std::floor(a) && p>=-1 && p<double(rows.size()) && p==std::floor(p))) return false;
        const double scale=x.n("scale",1);
        if(!(scale>=.34999 && scale<=3.00001))return false;
        s.scale=float(scale<.35?.35:scale>3?3:scale);
        s.alpha=int(a); r.parent=int(p);
        if(r.parent>=0) {
            if(!vectorRead(x,"offset",r.offset,10000) || !vectorRead(x,"angles",r.angles,36000)) return false;
            r.solid=x.flag("solid"); r.collides=x.flag("collides");
        }
        out.push_back(r);
    }
    for (size_t i=0;i<out.size();++i) {
        int parent=out[i].parent;
        for(int links=0;parent>=0;++links) {
            if(links>=32 || parent==int(i)) return false;
            parent=out[parent].parent;
        }
    }
    for(const auto& x:root.list("markers")){
        Vector3 p{};
        if(!vectorRead(x,"pos",p,50000)) return false;
        points.push_back(p);
    }
    return true;
}
