# 《隔离区13》 Quarantine Zone 13

> 单人第一人称写实恐怖射击 Demo ｜ Unreal Engine 5.9 ｜ 独立策划 / 开发：张明康

**作品链接**：[GitHub 源码与策划案](https://github.com/zmk86/QuarantineZone13) ｜ [B站实机演示视频（1 分 24 秒）](https://www.bilibili.com/video/BV1T62KzAEhz/) ｜ [Windows 可玩包下载（百度网盘，提取码 95cg）](https://pan.baidu.com/s/1UT3iO0ygpTmMjKoWNOuaUg?pwd=95cg)

《隔离区13》是一款以被封锁医院为舞台的单人第一人称恐怖射击 Demo。玩家只有两条命、没有自动回血，要用一把 AG14W 突击步枪、近战与破片手雷，清空住院部的 50 只感染者；两条命耗尽则隔离失败并重开。

本项目为个人求职作品集项目：**独立完成**核心循环与规则、数值模型、50 只感染者的点位编排、全套 UI 与状态机、音频分层调优、试玩迭代与 Windows 打包。

---

## 项目概览

| 项目 | 内容 |
| --- | --- |
| 类型 | 单人第一人称写实恐怖射击 |
| 引擎 | Unreal Engine 5.9（C++ / Blueprint / UMG） |
| 平台 | Windows PC（键鼠） |
| 单局时长 | 10–20 分钟 |
| 核心目标 | 清空医院住院部全部 50 只感染者；两条命耗尽即失败并重置重开 |
| 角色 | 独立策划（兼开发） |
| 文档 | [《隔离区13》游戏策划案 v1.0](docs/QuarantineZone13_GDD_v1.0.md) |

## 设计亮点

### 核心循环与流程闭环

围绕「探索—遭遇—清场—结算」设计单局循环：听门后的脚步与低吼 → 选择枪械点射、手雷清群或近战 → 确认「剩余 x / 50」→ 推下一间。主菜单、任务简报、行动 HUD、ESC 暂停、死亡结算（击杀数 / 用时 / 剩余生命）、胜利结算（击杀 50 / 50 与用时）由同一状态机串联。

```mermaid
stateDiagram-v2
    [*] --> Menu
    Menu --> Intro: 开始行动
    Intro --> Playing: 2.4s 简报 + 持枪亮相 / 拉栓
    Playing --> Pause: ESC
    Pause --> Playing: 继续行动
    Pause --> Menu: 重新开始 (ReloadLevel)
    Playing --> Dead: 生命归零
    Dead --> Playing: 第一条命重新部署
    Dead --> Menu: 最后一条命 4.6s 后重载
    Playing --> Victory: 剩余感染者归零
    Victory --> Menu: 0.5s 后可确认 / 8s 自动重开
```

### 感染者分级与数值模型

按威胁等级把 50 只感染者分为四类，建立「血量—部位倍率（头 / 躯干 / 四肢）—移速—攻击伤害—击杀玩家所需次数」数值表，并绑定 4 套皮肤实现“看外观识威胁”：

| 类型 | 数量 | 生命 | 击杀枪数（头 / 躯干 / 四肢） | 对玩家单次伤害（击杀所需） |
| --- | ---: | ---: | :---: | :---: |
| 普通感染者 | 30 | 100 | 2 / 4 / 8 | 340（3 下） |
| 疾行者 | 10 | 50 | 1 / 2 / 4 | 500（2 下） |
| 壮硕者 | 8 | 200 | 4 / 8 / 16 | 500（2 下） |
| 精英·狂暴者 | 2 | 300 | 6 / 12 / 24 | 500（2 下） |

- 玩家：1000 生命、2 条命、不自动回血；第一条命死亡保留已击杀数与计时，重新部署继续；最后一条命耗尽后 4.6 秒重载整局并回到主菜单。
- 武器：AG14W 突击步枪，30 发弹匣、800 发/分；单发伤害头部 50 / 躯干 25 / 四肢 12.5（头部与四肢伤害差 4 倍）。
- 近战：2 米范围、999 伤害、不消耗弹药（非精英 / 精英均可一击击杀，按最终构建口径）。
- 手雷：350–420 径向伤害、4.5–5.0 米半径，墙体与掩体阻断伤害，也会炸伤玩家自己。

### 关卡与节奏编排

- 医院住院部单张地图：23 个房间 + 7 段走廊；50 个感染者点位全部落在玩家可达的导航网格内。
- 每个房间保持少量感染者，走廊稀疏散落；手雷房 C#9 固定 4 只普通感染者（一颗雷清整间的高回报投掷点）；G2 伏击点与走廊布置疾行者承担突然冲出的惊吓节奏；精英驻守 R11 / R21 关键房间。
- 出生点与接待大厅保持安全区，避免开局冲脸；修复导航网格孤岛后，只把卡在不可达区域的点位挪到同房间拐角或帘子后等合理位置，不把房间里的感染者堆到走廊。
- 全部点位固定编排、不做运行时随机刷怪；重复游玩的提升来自地图记忆与部位命中率。

### 界面与反馈

- 全套界面统一视觉语言：暗色底图、冷灰文字、暗红点缀；主菜单、任务简报、HUD、暂停、死亡、胜利六个界面由同一状态机驱动。
- 菜单 / 简报 / 暂停 / 死亡 / 胜利期间统一隐藏玩家模型、枪械与模板 HUD；胜利界面出现 0.5 秒内忽略确认，防止最后一击的松手或连点跳过结算。
- 音频分六类：主菜单音乐、按钮音效、武器音效、感染者音效、玩家自身音效、2 分钟无缝循环环境底噪；感染者脚步声按距离衰减并保持方位可辨，追逐段节奏更急促，叫声按地图尺度控制传播距离。
- 通过 PIE 试玩迭代修复菜单误显 HUD、点击开始同步开火、用时统计错误、拉栓动作/音效丢失、第二条命枪上残留红球等问题。

### 性能与工程优化

- 修复导航网格 59 处孤岛，解决 17 只感染者无法追击的问题。
- 27 张贴图由 2048 压缩至 1024；50 只僵尸骨骼动画改为按需更新。
- 维持原有效果与数值不变，完成 Windows Shipping 构建与打包。

## 技术实现

- **C++ 状态机**：`Source/QuarantineZone13/QZObjectiveHUD.h / .cpp`（`AQZObjectiveHUD : public AHUD`，Canvas 绘制部分拆为 `QZObjectiveHUD_UI.inl`）集中管理 Menu / Intro / Playing / Dead / Victory 五个状态与暂停子状态，统一 UI 绘制、输入解锁时机、计时、击杀计数与 `ReloadLevel` 出口。
- **Blueprint / UMG**：感染者的部位伤害、近战、手雷、AI 接入、玩家生命与武器逻辑基于 Realistic Assault Rifle Template、Monster AI Kit 与 UrbanZombie3 资源包在引擎内搭建。
- **Python 编辑器脚本**：用于批量资源检查与迭代辅助。
- **工程结构**：单模块 `QuarantineZone13`，依赖 `Core / CoreUObject / Engine / InputCore / ApplicationCore / UMG / Slate / SlateCore`。

## 仓库结构

```text
QuarantineZone13/
├── QuarantineZone13.uproject
├── Source/
│   ├── QuarantineZone13.Target.cs
│   ├── QuarantineZone13Editor.Target.cs
│   └── QuarantineZone13/
│       ├── QuarantineZone13.Build.cs
│       ├── QuarantineZone13.cpp
│       ├── QZObjectiveHUD.cpp
│       ├── QZObjectiveHUD_UI.inl
│       └── QZObjectiveHUD.h
├── Config/
│   ├── DefaultEngine.ini
│   ├── DefaultGame.ini
│   ├── DefaultInput.ini
│   └── ...
├── docs/
│   └── QuarantineZone13_GDD_v1.0.md
└── README.md
```

## 运行与构建说明

本仓库为**轻量作品集仓库**：只包含源码、配置与策划文档，不含 `Content/`、`Build/`、`Binaries/`、`Intermediate/`、`Saved/` 等目录。

- 完整工程约 20+ GB（其中 `Content` 约 10.5 GB），打包版 Windows 压缩包约 1.7 GB，均不适合直接提交普通 Git 仓库。
- **实机演示视频**：[《隔离区13》UE5 独立开发实机演示｜写实恐怖僵尸 FPS（求职作品集）](https://www.bilibili.com/video/BV1T62KzAEhz/)（B站，1 分 24 秒）
- **可玩版本（Windows 打包版，约 1.7 GB）**：[百度网盘下载](https://pan.baidu.com/s/1UT3iO0ygpTmMjKoWNOuaUg?pwd=95cg)（提取码：95cg，永久有效）
- **从源码构建**：安装 Unreal Engine 5.9 → 将工程 `Content/` 放入同级目录 → 右键 `QuarantineZone13.uproject` 生成工程文件 → 用 UE 5.9 打开或执行 Windows Shipping 打包。

## 第三方资源与授权声明

- 项目使用了已购买 / 授权的三方资源：**Realistic Assault Rifle Template**（Infima Games）、**Monster AI Kit**、**UrbanZombie3** 等。
- 上述资源的模型、贴图、动画与音频不随本仓库分发，版权归原作者所有；本仓库仅包含本人编写的源码、配置与设计文档，用于求职作品集展示，非商业用途。

## 作者

**张明康** ｜ 2026 届 武汉城市学院 软件工程（本科）

求职方向：游戏策划（系统 / 战斗 / 关卡）

邮箱：3354411740@qq.com

GitHub：https://github.com/zmk86 ｜ 实机演示：https://www.bilibili.com/video/BV1T62KzAEhz/