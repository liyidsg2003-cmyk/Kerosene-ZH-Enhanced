#pragma once
#include <cmath>
namespace travel_rules {
inline bool nearer(float distance,float& best) {
    if (!std::isfinite(distance) || distance<0 || distance>best) return false;
    best=distance;
    return true;
}
struct Waypoint {
    bool seen=false, armed=false;
    float x=0,y=0;
    bool update(bool present,float px,float py,bool ready) {
        if (!present) { seen=false; armed=true; return false; }
        if (!std::isfinite(px) || !std::isfinite(py)) return false;
        if (seen && std::hypot(px-x,py-y)<1.f) return false;
        if (armed && !ready) return false;
        bool fire=armed;
        seen=armed=true; x=px; y=py;
        return fire;
    }
};
}
