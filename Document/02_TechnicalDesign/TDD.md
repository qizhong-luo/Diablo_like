# 技术设计草案

当前工程的静态核对结果见[项目状态](../05_Development/CurrentStatus.md)。以下保留原提案，GAS 尚待评审。

## 模板与角色控制
## 1. 当前项目结构

```text
E:\AIGameMaking\Game1
├── Diablo
│   ├── Config
│   ├── Content
│   │   ├── Characters
│   │   ├── Cursor
│   │   ├── LevelPrototyping
│   │   ├── TopDown
│   │   ├── Variant_Strategy
│   │   └── Variant_TwinStick
│   ├── Source
│   └── Diablo.uproject
└── Document
```

你的项目实际上包含三套不同的玩法模板。

| 模板 | 现有功能 | 后续用途 |
|---|---|---|
| TopDown | 俯视角、鼠标移动、角色跟随 | **主要开发基础** |
| TwinStick | 射击、敌人AI、范围攻击、投射物、刷怪 | 战斗系统参考 |
| Strategy | 单位选择、移动指令、策略视角 | 暂时保留 |

我建议以 TopDown 为基础，参考 TwinStick 中已有的战斗实现，暂时保留所有模板资源。

## 2. 当前已经具备的功能

| 功能 | 当前情况 |
|---|---|
| 俯视角摄像机 | 已有 |
| 角色移动 | 已有 |
| 鼠标点击移动 | 已有 |
| 鼠标长按持续移动 | 已有 |
| 导航寻路 | 已有相关实现 |
| Enhanced Input | 已有 |
| Niagara 特效支持 | 已有 |
| StateTree AI 支持 | 已有 |
| UMG 界面支持 | 已有 |
| 战斗系统 | 其他模板中有部分实现 |
| RPG 属性系统 | 待开发 |
| 装备与背包 | 待开发 |
| 技能与成长 | 待开发 |
| 游戏存档 | 待开发 |

目前 C++ 角色源码中的摄像机默认参数为：

- 摄像机距离：800 cm
- 摄像机俯角：60°
- 摄像机旋转：固定
- 角色朝向：自动朝向移动方向

**有一个值得提前注意的问题。** 从蓝图资产的父类信息来看，默认 TopDown 蓝图直接继承了引擎基础类，而项目中同时存在一套对应的 C++ 实现。

这意味着未来只修改 `DiabloCharacter.cpp`，未必会改变实际游戏中的角色行为。

正式开发前，需要先统一蓝图与 C++ 的继承关系。当前我只进行了静态检查，实际运行参数还需要进入编辑器验证。

# 整体技术架构

我建议采用 **C++ 负责底层系统，蓝图负责具体内容，数据资产负责数值配置** 的方式。

## 1. 技术分工

| 内容 | 推荐实现 |
|---|---|
| 角色移动与控制 | C++ |
| 属性与伤害计算 | C++ |
| 技能底层逻辑 | C++ / GAS |
| 具体技能表现 | Blueprint |
| 装备生成 | C++ |
| 装备基础数据 | Data Asset |
| 数值平衡 | Data Table / Curve Table |
| 敌人行为 | StateTree |
| 动画 | Animation Blueprint |
| 战斗特效 | Niagara |
| 用户界面 | UMG |
| 存档 | SaveGame + C++ |
| 关卡设计 | UE 编辑器 |

## 2. 是否使用 GAS？

GAS，即 Gameplay Ability System。

**对于这个项目，我倾向于使用。**

因为暗黑类游戏后期会出现大量相互影响的机制。

例如：

- 攻击造成火焰伤害。
- 火焰伤害使敌人燃烧。
- 攻击燃烧敌人时暴击率提高。
- 暴击后减少技能冷却。
- 装备进一步改变燃烧效果。

如果每件装备和每个技能都单独编写判断逻辑，后期维护成本会非常高。

建议使用以下体系。

| GAS 模块 | 用途 |
|---|---|
| Gameplay Ability | 技能、攻击、闪避 |
| Gameplay Effect | 伤害、治疗、增益、减益 |
| Attribute Set | 生命、法力、攻击、防御 |
| Gameplay Tag | 状态、伤害类型、技能分类 |
| Gameplay Cue | 战斗视觉与声音反馈 |

当前项目尚未在模块依赖中引入完整 GAS，未来需要单独配置。

## 3. 系统关系

```mermaid
flowchart TD
    A[玩家输入] --> B[角色控制器]
    B --> C[角色系统]
    C --> D[技能系统 GAS]
    D --> E[战斗结算]
    E --> F[属性系统]
    G[装备系统] --> F
    G --> D
    H[敌人AI] --> D
    E --> I[死亡与掉落]
    I --> J[背包系统]
    J --> G
    F --> K[UI系统]
    J --> K
    J --> L[存档系统]
    F --> L
```

玩家和怪物尽可能共享同一套属性、伤害和状态系统，减少重复开发。

## 目录约定
```text
Game1/
├── Diablo/
│   ├── Content/
│   │   ├── Game/
│   │   │   ├── Core/
│   │   │   ├── Characters/
│   │   │   ├── Enemies/
│   │   │   ├── Combat/
│   │   │   ├── Abilities/
│   │   │   ├── Items/
│   │   │   ├── UI/
│   │   │   ├── Maps/
│   │   │   ├── Data/
│   │   │   ├── VFX/
│   │   │   └── Audio/
│   │   └── 原有模板资源
│   └── Source/
│       └── Diablo/
│           ├── Core/
│           ├── Characters/
│           ├── Combat/
│           ├── Abilities/
│           ├── AI/
│           ├── Items/
│           ├── Inventory/
│           ├── UI/
│           └── Save/
│
└── Document/
    ├── README.md
    ├── AGENTS.md
    ├── 01_GameDesign/
    ├── 02_TechnicalDesign/
    ├── 03_GameBalance/
    ├── 04_ArtDirection/
    ├── 05_Development/
    ├── 06_Testing/
    ├── 07_Handover/
    └── 08_References/
```
