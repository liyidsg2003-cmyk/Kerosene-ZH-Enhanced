#include "editor_delete.h"
#include <cassert>
#include <cstdio>
int main() {
    edit_delete::Edge d;
    assert(!d.take(true,true,true));
    assert(!d.take(false,false,true));
    assert(d.take(false,true,true));
    assert(d.take(true,true,true));
    assert(!d.take(true,true,true));
    assert(!d.take(false,false,true));
    assert(!d.take(true,true,false));
    assert(!d.take(true,false,true));
    assert(!d.take(false,false,true));
    assert(!d.take(false,true,false));
    assert(d.take(true,false,true));
    edit_delete::Confirm c;
    assert(!c.accept(1,0.2) && !c.accept(2,0.3) && c.accept(2,0.4));
    assert(!c.accept(2,0.5) && !c.accept(2,2.1));
    assert(!edit_delete::stableRow(1,2,false,false));
    assert(!edit_delete::stableRow(1,1,true,false));
    assert(!edit_delete::stableRow(0,0,false,false));
    assert(edit_delete::stableRow(3,3,false,false));
    puts("editor_delete: passed");
}
