// Kerosene - UTF-16 / IME text queue pure tests (textqueue.h).
#include "../src/textqueue.h"
#include <cstdio>
#include <string>
static int g_fail=0,g_pass=0;
#define CHECK(c,what) do{if(c)++g_pass;else{++g_fail;std::printf("FAIL: %s\n",what);}}while(0)
using namespace textqueue;
int main(){
    // ASCII + BMP CJK
    {
        Utf16Queue q;
        q.pushCodepoint('a',1); q.pushCodepoint(0x4E2D,2); q.pushCodepoint(0x6587,3);
        auto e=q.take();
        CHECK(e.size()==3,"BMP chars: 3 events");
        CHECK(e[0].text=="a","ascii a");
        CHECK(e[1].text=="\xE4\xB8\xAD","中 utf8");
        CHECK(e[2].text=="\xE6\x96\x87","文 utf8");
    }
    // non-BMP emoji pushed as codepoint (atomic)
    {
        Utf16Queue q;
        q.pushCodepoint(0x1F600,10);
        auto e=q.take();
        CHECK(e.size()==1 && e[0].text=="\xF0\x9F\x98\x80","emoji codepoint atomic utf8");
    }
    // surrogate pair split across frames: high in frame 1, low in frame 2 -> must NOT be lost
    {
        Utf16Queue q;
        q.pushUnit(0xD83D,1);
        auto e1=q.take();
        CHECK(e1.empty() && q.pendingHigh()==0xD83D,"high surrogate held for next frame");
        q.pushUnit(0xDE00,2);
        auto e2=q.take();
        CHECK(e2.size()==1 && e2[0].text=="\xF0\x9F\x98\x80","cross-frame surrogate pair merged");
    }
    // lone low surrogate dropped; lone high followed by normal char drops high and keeps char
    {
        Utf16Queue q;
        q.pushUnit(0xDE00,1);
        CHECK(q.take().empty(),"lone low surrogate dropped");
        q.pushUnit(0xD83D,2); q.pushUnit('x',3);
        auto e=q.take();
        CHECK(e.size()==1 && e[0].text=="x","lone high dropped, following ascii kept");
    }
    // raw units pair
    {
        Utf16Queue q;
        const uint16_t u[2]={0xD83D,0xDE00};
        q.pushUnits(u,2,5);
        auto e=q.take();
        CHECK(e.size()==1 && e[0].text=="\xF0\x9F\x98\x80","pushUnits pair merged");
    }
    // IME dedupe: WM_IME_COMPOSITION result then WM_IME_CHAR same text within window -> duplicate
    {
        Utf16Queue q;
        q.addImeResult("\xE4\xBD\xA0\xE5\xA5\xBD",100);
        CHECK(q.isDuplicate("\xE4\xBD\xA0",110),"ime duplicate first char detected");
        CHECK(!q.isDuplicate("\xE4\xBD\xA0",900),"outside window not duplicate");
        q.pruneImeResults(1000);
        CHECK(!q.isDuplicate("\xE4\xBD\xA0",150),"pruned result not duplicate");
    }
    // clear drops pending high
    {
        Utf16Queue q;
        q.pushUnit(0xD83D,1); q.clear();
        CHECK(q.pendingHigh()==0,"clear drops pending surrogate");
    }
    // repeated same chars all kept
    {
        Utf16Queue q;
        q.pushUnit('a',1); q.pushUnit('a',2); q.pushUnit('1',3); q.pushUnit('1',4);
        CHECK(q.take().size()==4,"duplicate same chars preserved");
    }
    std::printf("textqueue_test: %d passed, %d failed\n",g_pass,g_fail);
    return g_fail?1:0;
}