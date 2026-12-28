# 资源来源与授权

本轮未引入外部资源。后续按资源名称、来源、作者、授权范围、凭证和工程路径登记。

M1 祭坛使用 UE 内置基础网格和项目模板模型，自制 M_Slate、M_Fire 材质。五种战斗音效使用 Sound 生成，经裁剪、低频过滤与单声道转换后导入 Diablo/Content/M1/Audio。原始音频留在本机 Diablo/Saved/M1Sound。

M1Armor.cpp 自制护甲网格使用 UE ProceduralMeshComponent 运行时生成，绑定现有 Manny 骨架。中文 HUD 和图标由 M1Arena.cpp 绘制。

渡鸦主题界面采用本项目生成的原创图集 Diablo/SourceArt/M1/T_RavenHUD.png，导入 UE 资源 /Game/M1/UI/T_RavenHUD。AM1Overlay 负责图集切片、球体液面、技能冷却、目标与暂停界面的动态绘制。

T_ClassMarks 为本项目生成的 4 × 4 原创图集，共四个职业徽记与十二个技能图标。原稿位于 Diablo/SourceArt/M1，导入 /Game/M1/UI。

SkillBranches.png 为本项目生成的 12 枚技能演化图标，仅用于 Document 下的离线预览。
