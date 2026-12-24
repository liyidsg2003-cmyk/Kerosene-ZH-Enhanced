#pragma once
namespace menuinput {
// The same button can arrive from ViceHook, a rescued tap and a mapped keyboard key.
struct Gate {
    double last=-10;
    bool pad=false,held=false,repeat=false;
    bool take(double now,bool down,bool edge,bool viaPad,int action){
        const bool cross=viaPad!=pad;
        const double gap=action==6?.25:cross?(action==5?.235:action==4?.185:.13):
                         viaPad?(action==5?.235:action==4?.185:.13):(action>=4?.085:.045);
        bool accepted=edge&&!held&&now-last>=gap;
        if(accepted){last=now;pad=viaPad;}
        if(!down)repeat=false;
        else if(!held)repeat=accepted&&action<4;
        held=down;
        return accepted;
    }
};
// Return one intent per frame. Cancel wins, fresh motion beats a simultaneous
// confirm, and a deliberate confirm beats held-key repeat.
template<class B> void resolve(B* b){
    int keep=-1;
    if(b[5].pressed)keep=5;
    else if((b[0].pressed&&b[1].pressed)||(b[2].pressed&&b[3].pressed))keep=-1;
    else{
        for(int i=0;i<5;++i)if(b[i].pressed){keep=i;break;}
        if(keep<0)for(int i=0;i<4;++i)if(b[i].fired){keep=i;break;}
    }
    for(int i=0;i<6;++i)if(i!=keep)b[i].pressed=b[i].fired=false;
}
}
