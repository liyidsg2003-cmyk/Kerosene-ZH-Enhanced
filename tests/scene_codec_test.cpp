#include "../src/json.cpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdarg>
std::string util::fmt(const char* f,...) {
    char buf[512]{};
    va_list args;
    va_start(args,f);
    vsnprintf(buf,sizeof(buf),f,args);
    va_end(args);
    return buf;
}
using J=json::Value;
struct Vector3 {float x,y,z;};
Vector3 vec(float x,float y,float z){return {x,y,z};}
struct SpawnReq {
    uint64_t key=0;
    Vector3 pos{},rot{};
    bool copy=false,rotGiven=false,visible=true,frozen=true,collision=true;
    int alpha=255;
    float scale=1.f;
};
#include "../src/scene_codec.inl"
bool valid(const J& doc){
    std::vector<Row> rows;
    std::vector<Vector3> marks;
    return decode(doc,rows,marks);
}
int main(){
    J root=J::object(),a=J::array(),e=J::object();
    root.set("format",J::string("KScene1"));
    assert(!valid(root));
    root.set("name",J::string("海边测试"));
    e.set("model",J::string("FF00112233445566"));
    e.set("pos",vectorValue(vec(1.25f,-2,3)));
    e.set("rot",vectorValue(vec(5,30,120)));
    a.arr.push_back(e);
    e.set("parent",J::number(0));
    e.set("offset",vectorValue(vec(1,0,3)));
    e.set("angles",vectorValue(vec(4,5,6)));
    e.set("alpha",J::number(127));
    a.arr.push_back(e);
    root.set("entities",a);
    J doc;
    assert(json::parse(json::write(root),&doc) && json::write(doc)==json::write(root));
    std::vector<Row> rows;
    std::vector<Vector3> marks;
    assert(decode(doc,rows,marks) && rows.size()==2 && rows[1].parent==0);
    assert(rows[0].spawn.key==0xFF00112233445566ull && rows[1].spawn.alpha==127 && rows[1].angles.y==5);
    auto damaged=[&](int i,const char* field,J val) {
        J copy=a;copy.arr[i].set(field,val);root.set("entities",copy);assert(!valid(root));
    };
    J wrong=doc;
    wrong.set("markers",J::string("bad"));
    assert(!valid(wrong));
    damaged(1,"parent",J::string("0"));
    damaged(0,"scale",J::boolean(false));
    damaged(1,"visible",J::string("false"));
    damaged(1,"parent",J::number(1));
    damaged(1,"parent",J::number(3));
    damaged(1,"parent",J::number(-2));
    damaged(1,"model",J::string("123abc"));
    damaged(0,"rot",J::array());
    damaged(0,"pos",vectorValue(vec(0,90000,0)));
    damaged(0,"scale",J::number(4));
    damaged(0,"alpha",J::number(-1));
    a.arr[0]=e;a.arr[0].set("parent",J::number(1));root.set("entities",a);
    assert(!valid(root));
    a.arr.resize(257);root.set("entities",a);
    assert(!valid(root));
    puts("scene_codec: passed");
}
