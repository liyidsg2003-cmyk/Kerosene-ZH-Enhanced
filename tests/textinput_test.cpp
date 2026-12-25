// Kerosene - frame input planner tests (textqueue.h planInputFrame / Utf16Queue).
#include "../src/textqueue.h"
#include <cstdio>
#include <string>
#include <vector>
static int g_fail=0,g_pass=0;
#define CHECK(c,what) do{if(c)++g_pass;else{++g_fail;std::printf("FAIL: %s\n",what);}}while(0)
using namespace textqueue;
static KeyPress key(int vk,uint64_t at,const std::string& text,uint32_t scan=0,bool editing=false,bool ctrl=false){
    KeyPress k; k.vk=vk;k.at=at;k.text=text;k.scan=scan;k.editing=editing;k.ctrl=ctrl;return k;
}
int main(){
    // 1) key + its WM_CHAR at the same ms: key first, key char path suppressed, character inserted once
    {
        std::vector<KeyPress> keys{key('A',100,"a",30)};
        Utf16Queue q; q.pushUnit('a',100,30);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        CHECK(plan.size()==2 && plan[0].kind==FrameAction::Key && plan[1].kind==FrameAction::Char,"key then char at same ms");
        CHECK(plan[0].suppress,"key char suppressed when same physical key delivered WM_CHAR");
        CHECK(!plan[1].suppress,"message char inserted");
    }
    // 2) key without WM_CHAR (keyToText path): key not suppressed, no char event
    {
        std::vector<KeyPress> keys{key('B',200,"b",48)};
        auto plan=planInputFrame(keys,{});
        CHECK(plan.size()==1 && plan[0].kind==FrameAction::Key && !plan[0].suppress,"key-only input not suppressed");
    }
    // 3) Backspace then char in same frame keeps arrival order (Backspace first)
    {
        std::vector<KeyPress> keys{key(0x08,100,"",14,true), key('C',110,"c",46)};
        Utf16Queue q; q.pushUnit('c',110,46);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        CHECK(plan.size()==3,"backspace + key + char");
        CHECK(plan[0].kind==FrameAction::Key && plan[0].index==0 && !plan[0].suppress,"backspace stays first");
        CHECK(plan[1].kind==FrameAction::Key && plan[1].index==1 && plan[1].suppress,"c key suppressed by its WM_CHAR");
        CHECK(plan[2].kind==FrameAction::Char,"c char after");
    }
    // 4) Ctrl+V / Ctrl+A shortcuts are never suppressed even if a char event shares the time
    {
        std::vector<KeyPress> keys{key('V',300,"",47,false,true)};
        Utf16Queue q; q.pushUnit('v',300,47);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        CHECK(plan[0].kind==FrameAction::Key && !plan[0].suppress,"ctrl shortcut not suppressed");
    }
    // 5) repeated same characters are all kept (no value-based dedupe)
    {
        std::vector<KeyPress> keys{key('A',100,"a",30), key('A',110,"a",30), key('A',120,"a",30)};
        Utf16Queue q; q.pushUnit('a',100,30); q.pushUnit('a',110,30); q.pushUnit('a',120,30);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        int charsCount=0; for(auto&p:plan) if(p.kind==FrameAction::Char) ++charsCount;
        CHECK(charsCount==3,"three repeated chars all planned");
    }
    // 6) key and WM_CHAR with different scan codes are not the same physical key (not suppressed)
    {
        std::vector<KeyPress> keys{key('A',100,"a",30)};
        Utf16Queue q; q.pushUnit('a',100,31);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        CHECK(!plan[0].suppress,"different scan code not treated as same key");
    }
    // 7) bare CR filtered, newline/control never enter text
    {
        Utf16Queue q; q.pushUnit('\r',1); q.pushUnit('\n',2); q.pushUnit(0x7F,3); q.pushUnit('x',4);
        auto chars=q.take();
        CHECK(chars.size()==1 && chars[0].text=="x","control chars including bare CR filtered");
    }
    // 8) IME result then per-character echo ("你" then "好"): both echoes dropped (consumed prefix)
    {
        Utf16Queue q; q.addImeResult("\xE4\xBD\xA0\xE5\xA5\xBD",100);
        CHECK(q.isDuplicate("\xE4\xBD\xA0",105),"IME first char echo duplicate detected");
        CHECK(q.isDuplicate("\xE5\xA5\xBD",110),"IME second char echo duplicate detected");
        CHECK(!q.isDuplicate("\xE5\xA5\xBD",115),"IME echo consumed: no further duplicate");
    }
    // 8b) IME full-string echo in one message is also dropped
    {
        Utf16Queue q; q.addImeResult("\xE4\xBD\xA0\xE5\xA5\xBD",100);
        CHECK(q.isDuplicate("\xE4\xBD\xA0\xE5\xA5\xBD",110),"IME full echo duplicate detected");
    }
    // 8c) Caps Lock: keyToText gives lowercase 'a' while WM_CHAR gives 'A' -> same physical key suppressed
    {
        std::vector<KeyPress> keys{key('A',100,"a",30)};
        Utf16Queue q; q.pushUnit('A',100,30);
        auto chars=q.take();
        auto plan=planInputFrame(keys,chars);
        CHECK(plan[0].kind==FrameAction::Key && plan[0].suppress,"Caps Lock key 'a' suppressed by WM_CHAR 'A' (same scan)");
    }
    // 8d) cross-frame: key inserted frame 1, WM_CHAR offloaded to frame 2 -> echo dropped once
    {
        PendingKey p; p.active=true; p.scan=30; p.text="a"; p.at=100;
        CHECK(consumePendingEcho(p,30,"A",108),"cross-frame Caps echo consumed");
        CHECK(!p.active,"pending cleared after consume");
        PendingKey p2; p2.active=true; p2.scan=30; p2.text="a"; p2.at=100;
        CHECK(!consumePendingEcho(p2,30,"a",500),"expired pending echo not consumed");
    }
    // 8e) message time freshness window (250 ms)
    {
        CHECK(freshMessageTime(1000, 900, 250), "message time 100 ms old is fresh");
        CHECK(freshMessageTime(1000, 750, 250), "message time exactly 250 ms old is fresh");
        CHECK(!freshMessageTime(1000, 700, 250), "message time 300 ms old is stale");
        CHECK(!freshMessageTime(1000, 0, 250), "message time 0 is never fresh");
    }
    // 9) empty frame
    {
        CHECK(planInputFrame({},{}).empty(),"empty frame plans nothing");
    }
    std::printf("textinput_test: %d passed, %d failed\n",g_pass,g_fail);
    return g_fail?1:0;
}