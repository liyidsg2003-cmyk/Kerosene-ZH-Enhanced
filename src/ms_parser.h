#pragma once
// Offline Menyoo .ms command language. Parse the entire file before scheduling any action.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
namespace ms {
// A stopped job can finish after the next macro has queued its own job.
inline bool finishWorker(unsigned epoch,unsigned active,bool& busy){
    if(epoch!=active)return false;
    busy=false;
    return true;
}
struct Step {
    std::string name,message;
    uint64_t key=0;
    int64_t arg=0;
    float x=0,y=0,z=0;
};
inline bool integer(const std::string& s,uint64_t& out){
    if(s.empty() || s[0]=='-' || s[0]=='+')return false;
    char* end=nullptr;
    out=std::strtoull(s.c_str(),&end,s.substr(0,2)=="0x"?16:10);
    return end==s.data()+s.size() && out!=UINT64_MAX;
}
inline bool flag(std::string t,int64_t& x){
    if(t=="true" || t=="on" || t=="1" || t=="yes" || t=="enable" || t=="enabled")x=1;
    else if(t=="false" || t=="off" || t=="0" || t=="no" || t=="disable" || t=="disabled")x=0;
    else return false;
    return true;
}
inline bool compile(std::string source,std::vector<Step>& out,int& line){
    out.clear();line=0;
    if(source.size()>131072 || source.find('\0')!=std::string::npos)return false;
    if(source.substr(0,3)=="\xef\xbb\xbf")source.erase(0,3);
    std::vector<Step> code;
    std::vector<std::pair<size_t,size_t>> loops;
    std::istringstream input(source);
    for(std::string s;std::getline(input,s);){
        ++line;
        if(s.size()>1024)return false;
        s=s.substr(0,s.find('#'));s=s.substr(0,s.find("//"));
        auto head=s.find_first_not_of(" \t\r");
        if(head==std::string::npos || s[head]==';')continue;
        s=s.substr(head,s.find_last_not_of(" \t\r")-head+1);
        Step q;
        q.name=s.substr(0,s.find_first_of(" \t"));
        auto at=s.find_first_not_of(" \t",q.name.size());
        auto rest=at==std::string::npos?std::string():s.substr(at);
        auto lower=[](std::string& a){for(char& c:a)if(c>='A' && c<='Z')c+='a'-'A';};
        lower(q.name);
        const auto& op=q.name;
        if(op=="notify"){
            if(rest.empty() || rest.size()>512)return false;
            q.message=rest;
            rest.clear();
        }
        lower(rest);
        for(char& c:rest)if(c==',' || c==':')c=' ';
        std::istringstream args(rest);
        std::vector<std::string> t;
        for(std::string a;args>>a;)t.push_back(a);
        auto n=t.size();
        auto number=[&](size_t i,float& f){if(i>=n)return false;char* end=nullptr;
            f=std::strtof(t[i].c_str(),&end);return !*end && std::isfinite(f);};
        if(op=="repeat"){
            uint64_t count;
            if(n!=1 || !integer(t[0],count) || !count || count>100 || loops.size()>=8)return false;
            loops.emplace_back(code.size(),size_t(count));continue;
        }
        if(op=="end"){
            if(n || loops.empty())return false;
            auto [a,b]=loops.back();loops.pop_back();
            size_t len=code.size()-a;
            if(!len || a+b*len>4096)return false;
            for(size_t i=0;i<(b-1)*len;i++){Step copy=code[a+i%len];code.push_back(copy);}
            continue;
        }
        if(op=="wait" || op=="sleep"){
            if(n!=1 || !integer(t[0],q.key) || q.key>600000)return false;
        }else if(op=="tp" || op=="teleport"){
            if(n!=3 || !number(0,q.x) || !number(1,q.y) || !number(2,q.z) ||
                std::abs(q.x)>25000 || std::abs(q.y)>25000 || std::abs(q.z)>5000)return false;
        }else if(op=="set_time"){
            if(n<1 || n>3)return false;
            for(size_t i=0;i<n;i++){
                uint64_t v;if(!integer(t[i],v) || v>(i?59:23))return false;
                (i==0?q.x:i==1?q.y:q.z)=float(v);
            }
        }else if(op=="set_time_scale" || op=="time_scale"){
            if(n!=1 || !number(0,q.x) || q.x<.05f || q.x>2)return false;
        }else if(op=="set_weather"){
            if(n<1 || n>2 || (n==2 && !flag(t[1],q.arg)))return false;
            if(t[0]=="-1")q.key=UINT64_MAX;
            else if(!integer(t[0],q.key) || q.key>64)return false;
        }else if(op=="god_mode" || op=="never_wanted" || op=="rainbomizer_traffic" || op=="rainbomizer_peds"){
            if(n!=1 || !flag(t[0],q.arg))return false;
        }else if(op=="spawn_vehicle" || op=="spawn_ped" || op=="give_item" || op=="equip_item"){
            if(n<1 || n>2 || !integer(t[0],q.key) || !q.key)return false;
            if(op=="spawn_vehicle"){
                q.arg=1;if(n==2 && !flag(t[1],q.arg))return false;
            }else if(op=="spawn_ped"){
                if(n==2){
                    if(t[1]=="defender" || t[1]=="bodyguard" || t[1]=="1")q.arg=1;
                    else if(t[1]=="attacker" || t[1]=="hostile" || t[1]=="2")q.arg=2;
                    else if(t[1]!="0" && t[1]!="neutral")return false;
                }
            }else{
                uint64_t v=op=="give_item"?1:0;
                if(q.key>UINT32_MAX || (n==2 && !integer(t[1],v)) || v>UINT32_MAX ||
                   (op=="give_item" && (!v || v>99)))return false;
                q.arg=int64_t(v);
            }
        }else if(op!="notify")return false;
        if(code.size()>=4096)return false;
        code.push_back(q);
    }
    if(!loops.empty() || code.empty())return false;
    out.swap(code);
    return true;
}
}
