# Diablo_like · 游戏规划与交接

**我们想做一款俯视角动作角色扮演游戏，让玩家捡到一件新装备后，愿意换一种打法再进地牢。**

按初版设想，玩家在 Windows PC 上用键鼠操控一名近战战士。固定斜俯视镜头下，玩家能同时看见身边的追兵、远处射来的弹道和重型怪的蓄力动作。打完一场，捡装备、选技能，再决定是走精英房冒险，还是去宝箱房补强。最后击败首领，带着新装备再次挑战。

## 先看哪个版本

| 目标 | 玩家能体验到什么 |
|---|---|
| M1 战斗原型 | 一间测试房、一个角色、一种近战怪。只用普攻、范围技和闪避，检验五分钟内走位和出招是否有趣 |
| M2 装备与成长 | 新装备和技能强化能改变玩家选择目标与出招的方式 |
| M3 完整试玩 | 15～30 分钟走完一座地牢，经历分岔、精英战、补给、首领和结算，形成 2～3 种打法 |

**M1 已完成本地原型，见[操作与测试](06_Testing/M1.md)。** 已确认沿用 UE 5.9 工程和约定的文档结构。上面的战士、单人离线模式及规模均来自初版建议。此前提到的按键参照和首个原型名称仍需核对。

## 阅读顺序

1. 先看[游戏设计](01_GameDesign/GDD.md)、[数值范围](03_GameBalance/Targets.md)和[美术方向](04_ArtDirection/Direction.md)。
2. 评审时对照[决策记录](05_Development/DecisionLog.md)、[开发路线](05_Development/Roadmap.md)和[验收清单](06_Testing/Acceptance.md)。
3. 接手工程时看[交接指南](07_Handover/Handover.md)、[当前状态](05_Development/CurrentStatus.md)和[技术设计](02_TechnicalDesign/TDD.md)。
4. 查阅[首次规划原文](08_References/OriginalPlan.md)，追溯当时提出的范围和理由。


## 职业界面

[通用 UI 规范](04_ArtDirection/UIStandard.md) · [四职业交互图鉴](04_ArtDirection/ClassPreview.html) · [铁卫与扩展位](04_ArtDirection/Classes.md)

## 当前界面 v1.3

[仅显示键位的战斗界面](04_ArtDirection/M1Look.png) · [铁卫技能树独立预览](04_ArtDirection/SkillTree.html)
