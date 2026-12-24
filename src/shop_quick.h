#pragma once
// A position is an index into actual parts. The middle entry always represents
// the current car, even when the stock slot is empty.
namespace quickshop {
struct Axis {
    uint32_t slot=0;
    int64_t before=-1;
    float base=0;
    std::vector<std::pair<float,uint32_t>> steps;
    int zero=0;
    void prepare(std::map<float,uint32_t> choices){
        choices[base]=uint32_t(before);
        steps.assign(choices.begin(),choices.end());
        zero=int(std::distance(choices.begin(),choices.find(base)));
    }
};
struct Scale {
    std::vector<Axis> axes;
    int pos=0,home=0,last=0;
    bool prepare(){
        if(axes.empty())return false;
        int lo=10000,hi=10000;
        for(auto& a:axes){
            if(a.before<0||a.steps.empty())return false;
            lo=std::min(lo,a.zero);
            hi=std::min(hi,int(a.steps.size())-1-a.zero);
        }
        pos=home=lo;last=lo+hi;
        return last>0;
    }
    auto target(const Axis& a,int index)const{return a.steps.at(a.zero+index-home);}
};
}
