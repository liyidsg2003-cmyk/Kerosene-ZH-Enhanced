struct PadFilter {
    double accepted=-10, released=-10;
    bool down=false,armed=false;
    bool take(double now,bool held,bool edge,bool select,bool back=false) {
        if (!held && down) released=now;
        bool allow=edge && !down && now-accepted >= (back?0.235:select?0.185:0.130)
                        && (now-released >= (back?0.065:0.032));
        if(!held) armed=false; else if(!down) armed=allow;
        down=held;
        if (allow) accepted=now;
        return allow;
    }
};
