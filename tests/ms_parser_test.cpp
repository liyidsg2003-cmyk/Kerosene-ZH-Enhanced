#include "ms_parser.h"
#include <cassert>
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    bool busy=true;
    assert(!ms::finishWorker(1,2,busy) && busy);
    assert(ms::finishWorker(2,2,busy) && !busy);
    int line=0;
    std::vector<ms::Step> code;
    for(int i=1;i<argc;i++){
        std::ifstream f(argv[i]);std::stringstream s;s<<f.rdbuf();
        if(!ms::compile(s.str(),code,line)){std::cerr<<argv[i]<<" failed line "<<line;return 1;}
        std::cout<<argv[i]<<" "<<code.size()<<" steps\n";
    }
    assert(ms::compile("repeat 2\nrepeat 3\nwait 1\nend\nset_time 17:08\nend",code,line));
    assert(code.size()==8 && code.back().y==8);
    assert(ms::compile("notify 中文 100%\ntp 1, 2, -3\nspawn_ped 0xabc hostile\nspawn_vehicle 5 no\ngive_item 23 5\nequip_item 4 0",code,line));
    assert(code[2].key==0xabc && code[2].arg==2 && code[3].arg==0);
    assert(ms::compile("equip_item 0x1234 0x44e21c90",code,line) && code[0].arg==0x44e21c90);
    for(auto bad:{"tp nan 1 1","tp 999999 0 0","wait -1","set_time 24","end","repeat 3\nwait 2","repeat 100\nrepeat 100\nwait 5\nend\nend","god_mode on\nexec bad","equip_item 0","equip_item 10 0x100000000","give_item 5 100","spawn_vehicle 1 yyy"}){
        assert(!ms::compile(bad,code,line) && code.empty());
    }
    std::cout<<"PASS ms parser\n";
}
