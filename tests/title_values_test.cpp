#include "title_values.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace titleValues;
    Word a=0,b=0;
    assert(allowed(start) && allowed(end-4) && !allowed(start+1) && !allowed(end) && !allowed(start-4));
    assert(encode("-1024",false,a) && value(a,false)==-1024);
    assert(encode("10",false,b) && match(3,false,a,b,0) && match(4,false,b,a,0));
    assert(!encode("2147483648",false,b) && !encode("-1.3",false,b) && !encode("NaN",true,b));
    assert(encode("1.25",true,a) && encode("1.25001",true,b) && match(0,true,0,a,b));
    assert(match(1,true,a,b,0) && match(2,true,b,b,0) && !match(3,true,b,a,0));
    assert(!reversiblePair(0,start+4,1));
    assert(!reversiblePair(0x100000000ull,start+4,0));
    assert(!reversiblePair(0,start+2,1));
    assert(reversiblePair(0,start,42) && reversiblePair(42,start,0));
    assert(reversiblePair(0x3f80000000000000ull,start+4,0x40000000u));
    puts("title_values: passed");
}
