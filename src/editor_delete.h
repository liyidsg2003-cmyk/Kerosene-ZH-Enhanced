#pragma once
namespace edit_delete {
// Track held keys even while a menu owns input. A rescued tap has no down state.
struct Confirm {
    int id=0;
    double at=0;
    bool accept(int selected,double now){
        if(selected>0 && id==selected && now>=at && now-at<1.5){id=0;return true;}
        id=selected; at=now;return false;
    }
};
inline bool stableRow(int before,int after,bool edited,bool moved){
    return before>0 && before==after && !edited && !moved;
}
struct Edge {
    bool wasDown = true;
    bool take(bool down, bool pressed, bool allowed) {
        const bool fire = allowed && !wasDown && (down || pressed);
        wasDown = down;
        return fire;
    }
};
}
