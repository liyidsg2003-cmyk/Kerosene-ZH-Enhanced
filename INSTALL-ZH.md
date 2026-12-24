# Kerosene 中文增强版 · 安装与更新

本包适用于 **Windows 上已配置 VISE 的 Vodka**，面向 GTA VI 故事模式，目标游戏构建为 Xbox Series 1.0.2.1。它是供 Windows 宿主加载的 x64 插件，不能直接在 Xbox 主机上安装。其他宿主和游戏版本未经验证。

## 下载与准备

1. 在 [中文分支发布页](https://github.com/liyidsg2003-cmyk/Kerosene-ZH-Enhanced/releases) 的 Assets 中下载名称以 **Kerosene-ZH-Enhanced** 开头、以 **Vodka-VISE.zip** 结尾的文件。GitHub 自动生成的 Source code 只供编译使用。
2. 可同时下载 SHA256SUMS.txt。在下载目录打开 PowerShell，运行下方命令，对照同名 ZIP 的校验值。若不一致，请停止安装并重新下载。
3. 完全退出游戏和 Vodka。找到 **vodka.exe 所在文件夹**。确认已安装能加载 ViceHook 插件的 VISE，并在 vise.ini 的 [vise] 段确认 enable_overlay = true。若没有相应运行环境，请先按所用宿主的说明配置 VISE。本包不含加载器、运行器或游戏。

```
Get-FileHash -Algorithm SHA256 .\Kerosene-ZH-Enhanced-*-Vodka-VISE.zip
```

## 安装或升级

1. **先备份。** 已有 Kerosene 的用户，将 plugins 下的 Kerosene.asi 和整个 Kerosene 文件夹复制到 plugins、mods 之外的独立备份目录。若 mods 中另有旧版 Kerosene.asi，请先将那份插件和对应数据移到备份目录，避免同时加载两份。
2. 将 ZIP 解压到临时目录，打开解压后的文件夹，把里面的 **plugins** 文件夹复制到 vodka.exe 同级。已有 plugins 时选择合并，替换本包提供的同名文件。请勿删除整个 plugins 目录。
3. 对照下方结构检查路径。若已打开宿主的 plugins 文件夹，就只复制包内 plugins 里的两个项目，避免多出一层 plugins。无需运行安装脚本，也无需更换根目录的 xinput1_4.dll、ViceHook.dll 或 vise_core.dll。

```
vodka.exe
vise.ini
plugins/
    Kerosene.asi
    Kerosene/
        locales/zh-CN.ini
        parts_zh.txt
        parts_compare.tsv
        vehicle_parts.txt
        ...
```

4. 启动游戏进入故事模式，默认按 **F4** 或手柄 **RB + 方向左** 打开。已有自定义键位时沿用旧设置。首次安装默认简体中文，旧配置若仍是英文，请在 Settings → Language 选择简体中文后重启游戏。

## 使用与注意事项

- **改键**　设置 → 快捷键管理。A 或回车开始录入，按一个键盘键或同时按两个手柄键。B 或退格取消，方向右管理单项。若 F11、F12 等已被其他插件占用，请自行改为闲置键。
- **改装**　先在「载具 → 改装店 → 我的方案与撤销」保存当前车辆方案。进入「赛事整车预设」，方向右查看明细，A 或回车应用。部分方案会降低动力档位。车辆兼容性、锁定项及已有驾驶辅助会影响结果。
- **试装**　支持预览的滑块用左右调整，A 确认，B 放弃。请等核对完成后再修改相同部位。建议先备份游戏存档，避免多个修改器同时控制同一车辆或角色。
- **更新**　仅从本中文分支的 Releases 下载新版。上游更新工具可能覆盖中文增强功能。全新安装默认关闭上游更新检查，已有设置继续生效。包内没有 settings.ini、个人方案或存档。
- **排查**　菜单打不开先查插件路径、重复加载、VISE 叠加层和自定义键位。配件名称或对比缺失时，确认和插件一起更新了整个配套数据目录。反馈时附游戏构建、宿主版本、输入设备和复现步骤，日志请先删除个人信息。
- **回滚或卸载**　退出游戏和宿主，把当前 Kerosene.asi 及 Kerosene 目录移出 plugins。需要回滚时，将安装前的两份备份放回原位置。保留新方案和设置的副本。无需移除 VISE 或其他插件。替换插件不会自动恢复已经写入的游戏存档。

本包为社区测试版。已完成构建和离线规则检查，未逐车、逐场实测。原项目、SDK 和其他依赖的许可合并在 plugins/Kerosene/LICENSES.txt 中。
