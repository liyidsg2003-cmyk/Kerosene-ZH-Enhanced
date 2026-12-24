bool paintOnly(uint32_t s) {
    switch(s) {
      case 0xFDB508CBu: case 0x96853611u: case 0x5A3D8325u:
      case 0x805D8F10u: case 0x46268FEEu: case 0xCA4AD6F8u: case 0x22C10B34u:
      case 0xB341236Fu: case 0x574AC2CDu: case 0x7E462AECu: return true;
      default: return false;
    }
}
void cosmeticOnly() {
    const Vehicle v=needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c=car(true);
    const bool zh=i18n::language()=="zh-CN";
    if (!c.readable || !game::nativeOk(kItemSlot)) {
        util::notify("%s",zh?"无法核对部件位置，未改动车辆":"Cannot verify slots");
        return;
    }
    beginBatch(zh?"随机外观（仅装饰）":"Cosmetics");
    openBatchNoForce();
    unsigned changed=0;
    for(auto slot:c.slots) {
        if(!paintOnly(slot)) continue;
        const auto &list=listed(slot);
        if(list.empty()) continue;
        auto old=readSlot(v,slot);
        size_t start=(GetTickCount()+unsigned(rand()))%list.size();
        for(size_t j=0;j<list.size();++j) {
            auto id=list[(start+j)%list.size()];
            if(!id || old==int64_t(id) || !fitsModel(v,id) || slotOf(id)!=slot || !automaticAllowed(slot,id,true)) continue;
            fit(v,slot,id,false);
            ++changed; break;
        }
    }
    endBatch();
    util::log("cosmetic only: %u paint/decal slots requested",changed);
    if(!changed) util::notify("%s",zh?"本车没有可核对的其他漆色、涂装或贴纸":"No other verified cosmetics");
}
int guidePage=-1;
void showGuide(ui::Menu& m) {
    if(i18n::language()=="zh-CN") m.link("改装效果与选件指南",guidePage,"查看当前抓地方案、按用途选轮胎，分清几何参数与操控效果。");
}
void buildGuide(ui::Menu& m) {
    const auto v=game::vehicle();
    const auto id=game::exists(v)?readSlot(v,0x40665BB5u):-1;
    const std::string fitted=id>0?partName(uint32_t(id)):"未读到";
    m.info("当前抓地方案","整套轮胎可能同时更换抓地、胎纹和胎壁。先换整套，再单独改抓地。返回此页复查。",[fitted]{return fitted;});
    m.info("三项损失系数","依次为公路材质、湿地、越野材质。数值越小，对应惩罚越轻。系数不能直接换算成实际抓地百分比。");
    m.info("全车、前轴与后轴","1 至 21 每组三项依次改全车、前轴、后轴。它们共用一套胎质，区别在作用范围。先试全车，前后混搭需实测。");
    m.info("日常与雨天","日常以 #10 标准胎作对照。雨天可试 #4 全地形或 #7 拉力。#1 湿地损失低，但公路滑动抓地也较低。");
    m.info("干地过弯","先试 #13 运动，再比较 #19 赛道。后者公路材质惩罚低，湿地和非铺装惩罚大。雨天别照搬干地设置。");
    m.info("高速与极速","比较 #13、#19。公路滚阻惩罚不同，极速还受动力、传动和风阻限制。尾翼和综合调校也可能改风阻。");
    m.info("直线加速","#16 为直线加速胎所用配置。实际起步还取决于驱动轴和动力。相同路段、天气和油门下比较轮胎空转。");
    m.info("漂移与转向","漂移胎 #22 和赛道胎 #19 指向同一抓地配置。想增加反打余量，查看转向齿条。转向极限与侧向附着要分开看。");
    m.info("泥地与烂路","#1 偏越野、#4 全地形、#7 拉力沙地。常托底可先试前后高度 #33（+0.03），再按需升高。");
    m.info("特殊编号","23 至 26 为摩托，27 至 29 为自行车。30 同 4，31 同 13。32 联动多项操控参数，不建议普通车使用。");
    m.info("悬挂与高度","前后高度 #1 至 #30 对应 -0.01 至 -0.30，#31 至 #60 对应 +0.01 至 +0.30。整车悬挂编号另排，以偏移值为准。");
    m.info("倾角与转角","外倾改变轮顶倾斜，未发现它直接写入转向极限。转向齿条中有 0.95 和 1.31 两个转角设置，过大不保证更能过弯。");
    m.info("轮宽、轮距与偏距","轮宽改单轮宽度，轮距改左右布局，偏距改轮圈安装位置。表中几何值不代表摩擦系数，注意轮拱干涉。");
    m.info("轮毂、胎纹与胎壁","轮毂款式、胎纹和胎壁未发现直接设定抓地方案。轮圈尺寸与车轮整体尺寸可分调。换整套胎会联动其他项目。");
    m.info("尾翼与套件","部分尾翼会改变风阻。赛车姿态还会换轮胎和综合调校。只想换颜色请用仅装饰随机。");
    m.info("另一个抓地力开关","载具性能里的 1 至 5 倍抓地力通过追加下压力实现，约 72 公里每小时达到全额。对比轮胎时建议保持 1 倍。");
    m.info("如何比较","先保存原车。每次只改一项，同车同路同天气，比较固定速度下的转弯半径、刹车距离与出弯打滑。");
}
