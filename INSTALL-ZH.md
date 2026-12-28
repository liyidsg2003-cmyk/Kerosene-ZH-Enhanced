# Kerosene 中文增强版安装与回滚

[下载通用 ZIP](https://github.com/liyidsg2003-cmyk/Kerosene-ZH-Enhanced/releases/download/v0.15.0-alpha.zh.4.local3/Kerosene-ZH-Enhanced-v0.15.0-alpha.zh.4.local3.zip) · [SHA-256 校验文件](https://github.com/liyidsg2003-cmyk/Kerosene-ZH-Enhanced/releases/download/v0.15.0-alpha.zh.4.local3/SHA256SUMS.txt)。下载后可在 PowerShell 运行 `Get-FileHash .\Kerosene-ZH-Enhanced-v0.15.0-alpha.zh.4.local3.zip`，与校验文件中的值比对。

Windows x64 · GTA VI 故事模式 · 目标构建 Xbox Series 1.0.2.1。仅用于 Windows 宿主，不能直接安装到 Xbox 主机。

## 升级到 zh.4.local3

从 zh.2 或更早版本升级，请先退出游戏和宿主，备份旧版 `Kerosene.asi` 和整个 `Kerosene/`，再同时更新插件和配套数据，保留个人设置、收藏和方案。使用 zh.4.local2 原包的玩家只需替换 ASI，并补齐缺失的 `Kerosene/LICENSES.txt`。

使用实验性数值编辑前请另行备份游戏存档。撤销依赖原角色和数值仍然匹配，回滚插件无法恢复已写入的存档。仅加载可信的本地宏。

## 真车评分 / 车内扫描

载具评分页与「独特的载具改装」首页右下角的浮窗默认先显示原厂「基础」评分。打开游戏自己的车辆评级面板（开引擎盖、进改装店，或坐在车内持续按住方向键上）后，本修改器只读面板显示的数字，标成「当前」。本版不再在载具页自动发送扫描键，也不需要另装 WAiNK Scanner。

坐在车内时，游戏自身的手机点按、相机/取景器与翻页逻辑保留。只有持续按住方向键上超过约 0.25 秒且游戏未识别到相机动作时，Kerosene 才逐帧补传按住状态，松开即停；取景器打开且准星未选中外部车辆时，辅助选中自身车辆，让原生评级面板能弹出并读回当前评分。原生调用布局与 1.0.2.1 地址参考 Says24/WainkScanner v1.1.0（MIT），许可声明保留在源码文件头；随包不再附带 WAiNK Scanner 插件或脚本。

## 选对安装目录

Vodka 和 Darner 共用一个 ZIP。解压到临时目录，把 **`Kerosene.asi` 和整个 `Kerosene/` 文件夹** 一起复制到下表对应的目录。只选一行，不要多套一层文件夹。

| 当前环境 | 必需前置 | 两项一起放到 | 默认菜单键 |
| --- | --- | --- | --- |
| Vodka 已装 VISE | VISE 的 ViceHook 兼容支持，开启叠加层 | `vodka.exe` 同级的 `plugins\` | F4 |
| Vodka + 独立 ViceHook 0.33 | ViceHook 0.33.0 | `vodka.exe` 同级的 `mods\`（ViceHook.dll、Kerosene.asi、Kerosene\ 并排） | F4 |
| Vodka 独立 ViceHook | 根目录加载器和 `mods\ViceHook.dll` | `vodka.exe` 同级的 `mods\` | F4 |
| Darner | `ViceHook.dll` 放在 mods 内，启用模组 | `%LOCALAPPDATA%\darner\mods\` | F6 |

手柄均可按 **RB + 方向左**。已有自定义键位时以个人设置为准。全新安装默认简体中文。

**升级前**退出游戏和宿主，将旧的 `Kerosene.asi` 和整个 `Kerosene/` 备份到加载目录之外。合并数据目录，替换同名文件，保留自己的设置、收藏和方案。确保只有一份 Kerosene 在加载。

## 分环境安装

通用包只含修改器和配套数据。已能打开原版菜单的用户可沿用原有前置。首次使用独立 ViceHook 时，可从[上游同版本发布页](https://github.com/ACDevkit/Kerosene/releases/tag/v0.15.0-alpha)获取下文对应的前置文件。只取缺少的依赖，避免用上游安装脚本覆盖增强版。

## 随包 SDK 与 ViceHook 版本

本版随包 SDK 为 ViceHook 0.33.0；需要新功能（KERO Radio、Handling Tuner、车牌、截图等）时请配官方 ViceHook 0.33.0。仅有老版/VISE 兼容桥时，新功能会显示不可用，其余功能照常。

### Vodka 已装 VISE 且另放了 mods\ViceHook.dll

VISE 会因外部 ViceHook 停用自己的兼容桥，`plugins\` 下的 Kerosene 会加载失败（`required ViceHook compatibility bridge is unavailable`）。把 `Kerosene.asi` 和 `Kerosene\` 移到 `mods\`，与 `ViceHook.dll` 并排，由 ViceHook 0.33.0 加载即可；`VISE` 其余插件不受影响。

### Vodka 已装 VISE

1. 在 `vodka.exe` 所在目录打开 `vise.ini`，确认 `[vise]` 段有 `enable_overlay = true`。保留现有 `xinput1_4.dll`、`vise_core.dll` 和 `ViceHook.dll`，不要再装独立加载器。
2. 复制后应看到 `plugins\Kerosene.asi` 和 `plugins\Kerosene\`。用 `vodka-launcher.exe` 启动，进入故事模式按 **F4**。

### Vodka 独立 ViceHook

1. 未装 VISE 且缺少前置时，从上游 `Kerosene-0.15.0-alpha-larp.zip` 取 `bin\xinput1_4.dll` 放到 `vodka.exe` 旁边，取 `mods\ViceHook.dll` 放进同级 `mods\`。如已有其他加载器占用同名文件，先确认用途，避免覆盖。
2. 把增强版的两项放到同一个 `mods\`，让 `Kerosene.asi` 与 `ViceHook.dll` 并排。用 `vodka-launcher.exe` 启动，进入故事模式按 **F4**。此方式由 ViceHook 加载，Vodka 的原生 Mods 开关不控制菜单。

### Darner

1. 在资源管理器地址栏输入 `%LOCALAPPDATA%\darner`。如果通过 F1 的 DARNER FOLDER 或 `DARNER_HOME` 改过位置，以下操作都在实际数据目录完成。
2. 打开或新建 `mods` 文件夹。缺少前置时，从上游 `Kerosene-0.15.0-alpha-victory-darner.zip` 取 `mods\ViceHook.dll` 放进去。复制增强版后，确认 `ViceHook.dll`、`Kerosene.asi` 和 `Kerosene\` 三项并排。
3. **v2026.12.08.01 及以后**，关闭 Darner，在数据目录打开或新建 `darner-settings.txt`，添加或修改为单独一行 `DARNER_MODS=1`。不要写到 Windows 环境变量。使用 `Play-Darner.cmd` 时，脚本所在目录的 `darner-settings.txt` 也要设置这一行。
4. 重启进入故事模式，按 **F6**。更新 Darner 后若菜单消失，先检查模组开关是否被重置。

通用包已逐文件核对。Darner 安装步骤依据上游说明，增强版尚未在 Darner 内实测。

## 使用与注意事项

- **改键**　设置 → 快捷键管理。A 或回车开始录入，按一个键盘键或同时按两个手柄键。B 或退格取消，方向右管理单项。Vodka 下保留 F11。其他快捷键如有冲突，请改为闲置键。
- **改装**　先在「载具 → 改装店 → 我的方案与撤销」保存当前车辆方案。进入「赛事整车预设」，方向右查看明细，A 或回车应用。部分方案会降低动力档位。车辆兼容性、锁定项及已有驾驶辅助会影响结果。
- **试装**　支持预览的滑块用左右调整，A 确认，B 放弃。请等核对完成后再修改相同部位。建议先备份游戏存档，避免多个修改器同时控制同一车辆或角色。
- **更新**　仅从本中文分支的 Releases 下载新版。上游更新工具可能覆盖中文增强功能。全新安装默认关闭上游更新检查，已有设置继续生效。包内没有 settings.ini、个人方案或存档。
- **排查**　菜单打不开先查插件路径、重复加载、VISE 叠加层和自定义键位。配件名称或对比缺失时，确认和插件一起更新了整个配套数据目录。反馈时附游戏构建、宿主版本、输入设备和复现步骤，日志请先删除个人信息。
- **回滚或卸载**　退出游戏和宿主，把当前 Kerosene.asi 及 Kerosene 目录移出对应的插件目录。需要回滚时，将安装前的两份备份放回原位置。保留新方案和设置的副本。无需移除 VISE 或其他插件。替换插件不会自动恢复已经写入的游戏存档。

本包为社区测试版。已完成构建和离线规则检查，未逐车、逐场实测。原项目、SDK 和其他依赖的许可合并在 Kerosene/LICENSES.txt 中。
