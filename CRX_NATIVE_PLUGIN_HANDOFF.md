# CAXA CRX 原生插件｜跨对话接续与开发记录

> **新对话第一步：先完整阅读本文件，再检查 GitHub 当前分支和本地 Changes；不要从聊天记忆直接改代码。**
>
> 本文件是 CRX 原生插件这条独立开发线的交接入口和持续工作日志。后续每次实质性操作都必须更新本文件，记录修改、验证和未解决事项。

- 记录日期：2026-11-27
- 仓库：`https://github.com/y2662151417/caxa-library-helper`
- 当前开发分支：`feature/crx-native-plugin`
- 主分支：`main`（本开发线暂不合并、不修改）
- 本次交接文件：仓库根目录 `CRX_NATIVE_PLUGIN_HANDOFF.md`

---

## 1. 项目边界与已确认架构

当前项目目标是 **CAXA 电子图板 2024 的 Python/Tk + CRX 原生引擎协同助手**，不是让 CRX 全面替代原有 Python 助手。

用户于 2026-11-30 已明确选择方案 B，职责固定如下：

- **Python/Tk：** 助手悬浮窗、Excel 图号/正式块名映射、配置管理、操作流程、任务状态和结果展示。Excel 仍是图号与正式块名称映射的唯一数据来源。
- **C++ CRX：** CAXA 进程内的原生 CAD 操作引擎，负责实体/图层/线型读取、选择集、图元属性修改，以及后续块和属性操作。
- **AutoHotkey v2：** 只保留必要的窗口激活、命令触发和流程辅助；不再承担核心实体修改，也不维护第二份图号映射。

架构决策已经确认，但 Python → AHK → CRX 的正式通信接口尚未实现。本阶段先完成 CRX 原生读取、选择和修改接口，再接入 Python 界面。不得因此重写、删除或覆盖现有 Python 助手。

CRX 源码只在独立分支 feature/crx-native-plugin 开发；不得擅自合并到 main，不得删除其他分支或用户本地文件。

## 2. 当前命令与实现状态

当前 C++ CRX 原型注册以下六条命令：

| 命令 | 当前功能 | 操作性质 |
|---|---|---|
| CAHELP | 输出插件命令说明 | 只读 |
| CAINFO | 读取当前活动图纸标题和完整路径 | 只读 |
| CALAYERS | 遍历当前图纸图层表，输出图层名称和颜色索引 | 只读 |
| CAENTITIES | 统计模型空间实体数量，读取前 30 个实体的类型、图层、颜色索引、线型和线宽 | 只读 |
| CASELECT | 人工选择实体，读取选择集数量及前 30 个实体属性 | 只读 |
| CASETBYLAYER | 按源颜色索引筛选已选实体，修改目标图层及颜色/线型/线宽随层 | **写操作，需二次确认** |

### 2.1 CAENTITIES

- 只扫描模型空间，不递归块定义内部实体，不扫描布局空间。
- 实体以 CRxDb::kForRead 打开，读取后关闭。
- 类型标识使用 CRxObject::isA() → CRxClass::m_lpszClassName。
- 图层名称通过 layerId() 得到 ObjectId，再用 crxdbOpenObject(CRxDbLayerTableRecord*, ObjectId, kForRead) 直接打开图层记录并调用 getName()。
- 线型名称通过 linetypeId() 得到 ObjectId，再用 crxdbOpenObject(CRxDbLinetypeTableRecord*, ObjectId, kForRead) 直接打开线型记录并调用 getName()。
- 上述直接打开记录的方式参照用户上传 SDK 的官方 ObjectCRX_Samples/Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp 示例；不再使用此前失败的符号表 iterator seek 路径。
- 颜色读取只显示 CRxDbEntity::colorIndex() 原始索引，不推断 TrueColor / ByLayer / ByBlock。用户此前单直线实测返回 255，而属性面板显示 ByLayer。
- 线宽读取使用 CRxDbEntity::lineWeight()。
- 每次最多展开前 30 个实体属性，其余只计数。

### 2.2 CASELECT

- 使用 CRX 选择集 API 提示用户人工选择实体。
- 读取选择集长度、实体 ObjectId、实体类型、图层、颜色索引、线型和线宽。
- 只读，不修改图纸；用于验证选择集和实体打开路径。

### 2.3 CASETBYLAYER

- 先输入源颜色索引（当前允许 1–254），再输入一个已存在的目标图层名称，然后人工选择处理范围。
- 只修改选择集中 colorIndex() 与源颜色索引完全匹配的实体；不匹配对象跳过。
- 二次确认后，将匹配实体移至目标图层，并把颜色、线型和线宽设为 ByLayer。
- 修改前读取原图层、原线型、原线宽和原 ACI 颜色索引；任一 setter 失败时尝试逐项补偿恢复，并记录回滚不完整的情况。该恢复不是数据库事务，也不是整个选择集的原子操作；先前已成功修改的实体不会因后续实体失败而自动整体撤销。
- 只修改所选实体本身，不修改块内嵌套子实体；不自动保存图纸；线型比例保持原值。
- 当前明确拒绝源颜色索引 255：用户此前实测 ByLayer 实体的原始 colorIndex() 返回 255，暂不将其当作普通 ACI 颜色。
- 无匹配时的结果消息同时显示预检不可读取对象数和其余可读对象中无匹配颜色的结果，避免混淆。
- 目前需要用户手动输入源颜色和目标图层，尚未由 Python Excel 映射自动传入参数。

### 2.4 当前验证状态（截至 2026-11-30）

- 历史实测已证明：上一版 CAENTITIES 在空白图纸中可统计 0 个实体；单直线图纸可统计 1 个实体、读取失败 0；类型标识为 CRxDbLine，颜色索引原始值 255，线宽 ByLayer。
- 历史实测中，图层/线型名称读取成功数曾为 0。当前源码已改用 SDK 官方示例中的 ObjectId 直接打开记录方式，但**本轮新代码尚未由用户本机编译或在 CAXA 2024 实机验证**，不能宣称问题已解决。
- CASELECT 和 CASETBYLAYER 是本轮新增命令，也尚未编译或实机验证。
- SDK 静态核对已确认：CrxDb.lib 中存在 crxdbOpenCRxDbObject、记录 getName、实体 setLayer、setLinetype、setColor、setColorIndex、setLineWeight 和 CRxCmColor::setColorMethod 导入符号；CrxEdApi.lib 中存在选择集 API 与 crxedGetInt、crxedGetStringB。
- 未调用未确认导出的 CRxDbEntity::color() getter 或 CRxCmColor::isNone()；颜色读取仍为原始 colorIndex()。
- 代码已实现、SDK 静态核对、MSVC 编译通过、CAXA 实机通过是不同层级，必须分别记录。

可见入口文件：crx-native-plugin/src/CrxEntryPoint.cpp。编译输出路径和测试步骤见 crx-native-plugin/README_先看我.txt。

## 3. Git 与远程仓库状态（2026-11-30）

### 3.1 分支

- 仓库：y2662151417/caxa-library-helper
- 当前开发分支：feature/crx-native-plugin
- 分支 HEAD 会随本轮提交继续变化；以 GitHub Desktop 当前 `feature/crx-native-plugin` 的最新提交为准，不使用历史 SHA 推断当前 HEAD。
- 主分支：main，最近核验 HEAD 为 1485f36417753f9165f107ad961163f217bf2fac。
- 本轮只允许在 feature/crx-native-plugin 工作，不修改 main。

### 3.2 相关提交

- 56d0defa6ff1f311727d9df170c72879fe10efca：按 ObjectId 直接打开图层/线型记录；新增 CASELECT 和初版 CASETBYLAYER。
- 454da065e700b47c013e5df30cfef54578c16775：移除未确认导出的实体颜色 getter，保留原始 colorIndex。
- 70fd7028926f80b8169f49402d8fd0f00910fc69：增加源颜色索引筛选和颜色索引回滚。
- 78a8d62d17af783e664428af1fbe730b50d2c04e：同步 CAHELP 命令说明和运行日志标签。
- d23358f527f8438b4209d35b2733c3db8b744200：更新开发阶段说明，记录 B 架构和原生实体接口。
- 70d048f13a4b3d6e3b1d911212f704248157ce29：更新插件 README 和安全测试步骤。
- 4678837392e1e61c38b15a3063ef876d4e6e9213：显式包含 stdio 并显示选择集预检读取失败数。
- 805cc1f8e35cdfced6e02dd4a7769e7cef29ab60：Debug/Release 统一 v143，Windows SDK 固定为 10.0.22621.0。
- 267552159b9492f4cabbc50dc03bf9e6698a00f8：显式包含 dbmain.h。
- f1d10e082aa1ad1b99d22c13c148e64cb179bc74：同步 README 的 v143 编译要求和写操作安全边界。
- 473221c7c0149f6a1dd0f7642d2023a75c42655e：记录本轮 SDK 头文件审查和工程配置修正。
- f21198b3fd68a270c9e2d20fbc0fd7f30eb55b01：修正 CASETBYLAYER 无匹配分支，区分预检不可读对象与可读但颜色不匹配对象。
- e205021da2f5e62a781c5556187beec005f3644d：README 明确 CASETBYLAYER 不是整批原子事务。
- 48f021aa0eb0144e0f6be1954603bb25042325ed：开发阶段说明记录逐实体补偿恢复和非原子批处理边界。
- e387809a4af17ea38aa4179e9ff81641066d75d8：在 CASETBYLAYER 二次确认框中增加非原子操作警告，并澄清失败统计措辞。
- 87b1006caa42424694241e459248f3cd670b9e59：阶段说明记录确认框安全提示。
- 0d8f50bbc41069e02c98b830e89b699e42ab9abb：README 同步逐实体恢复限制。
- eebb5dc6178a3048aea262fef3b56910986117b2：同步开发阶段说明中的诊断修正记录。

### 3.3 工程目录与本地工作区

- 用户上传的工作区快照已确认实际 Visual Studio 工程为 crx-native-plugin/CAXAHelper.sln，项目文件为 crx-native-plugin/CAXAHelper.vcxproj。
- 快照中仓库根目录还存在一套内容相同的 CRX 工程副本；在用户明确授权前，不删除、不移动、不覆盖根目录副本。
- 早期截图中的 16/17 项 Changes 是历史状态，用户随后已提交并同步多轮修改。当前 GitHub Desktop 本地 Changes 数量无法通过远程接口读取；新一轮操作必须以用户本机 GitHub Desktop 为准，不得继续引用旧数量。
- 远程开发分支已包含 crx-native-plugin/ 工程源码和文档；不要再把这些文件描述为“尚未上传”。
- .gitignore 已包含 Visual Studio 缓存、构建产物、CRX、PDB、日志和用户配置等忽略规则。不要提交 SDK 安装目录、Inc/Lib、官方 Samples、真实图纸、客户数据、图号/块名清单或本机配置。

## 4. 工程目录保护规则

- 当前实际 Visual Studio 工程路径：E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\CAXAHelper.sln。
- 对应项目文件：E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\CAXAHelper.vcxproj。
- 当前源码入口：E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\src\\CrxEntryPoint.cpp。
- 最新构建输出预期路径：E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\build\\x64\\Release\\CAXAHelper.crx。
- 根目录的 CAXAHelper.sln、.vcxproj 和 src/ 是此前工作区快照中发现的重复副本。它们与子目录工程内容一致，但不是当前截图/构建产物对应的实际工程目录。
- 未经用户明确确认，不删除、不移动、不覆盖根目录副本；不调整 .sln / .vcxproj 路径、SDK include/lib 路径或工具集。

## 5. 下一轮建议执行顺序

1. GitHub Desktop 确认当前分支为 feature/crx-native-plugin，点击 Fetch origin → Pull origin。
2. Visual Studio 打开完整路径 E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\CAXAHelper.sln，选择 Release | x64（工程已指定 v143 + Windows SDK 10.0.22621.0），执行“生成 → 重新生成解决方案”。
3. 成功后确认新文件：E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\build\\x64\\Release\\CAXAHelper.crx。卸载旧版插件或重启 CAXA，再加载新 CRX。
4. 在现有单直线测试图运行 CAENTITIES，确认类型、图层名称、颜色索引、线型名称和线宽。
5. 运行 CASELECT，选择同一条直线，确认选择集总数、成功打开实体数和读取失败数。
6. 只在自制临时图中运行 CASETBYLAYER：创建/确认目标图层 0，画一条颜色索引为 1 的测试直线，输入源颜色 1、目标图层 0，选择该直线并二次确认；检查属性后执行一次撤销。
7. 若编译失败，提供完整错误列表和“输出”窗口；若 CAXA 闪退，不要重复运行，读取 %TEMP%\\CAXAHelper_CAENTITIES.log 最后几行。
8. 上述 CRX 原生功能实机通过后，再设计并实现 Python → AHK → CRX 的参数通信，让 Python 的 Excel 映射驱动源颜色和目标图层；不要在底层 API 尚未验证前接入完整悬浮窗。
9. 每次实质性操作更新本文件和 crx-native-plugin/docs/开发阶段说明.txt，记录修改、构建、实测证据与剩余风险；不把源码完成等同于实机通过。

## 6. 后续协作硬规则

后续对话和开发操作必须遵守：

1. **先读交接，再动代码。** 每个新对话先读本文件、查看当前分支和工作区状态，再阅读将要修改的实际源文件；不能只靠历史聊天摘要。
2. **严格区分事实和推断。** 明确写出“源码已实现”“本地编译通过”“CAXA 实机已验证”分别代表什么，不互相替代。没有实测证据就标记为未验证。
3. **一次聚焦一个模块。** 先确认问题和验收条件，再改动；不要为了增加版本号而堆叠无关模块。
4. **保留用户现有工作。** 不执行 `reset --hard`、`clean`、批量 discard，不覆盖用户本地未提交文件。删除重复文件、重命名工程、改变目录结构前先核对并说明，等待用户确认。
5. **分支隔离。** CRX 开发只在 `feature/crx-native-plugin` 进行；未经用户明确同意，不合并 `main`，不删除其他分支。
6. **每次操作留痕。** 每次实质性改动后更新本文件的“工作日志”，写明日期、修改文件/路径、修改目的、验证命令及结果、是否提交、剩余风险。若本轮没有代码改动，也记录检查结果和未解决事项。
7. **提交前核对。** 先逐项审查 Changes，排除缓存、编译输出、用户配置和无关文件；说明将提交的文件和目的。不得把“本地有文件”说成“远程已提交”。
8. **保护公开仓库。** 仓库为公开仓库。不得提交公司 EXB/DWG/DXF、真实客户图纸、图号/块名称清单、用户数据库、个人配置、备份、日志、凭据或未经许可分发的 CAXA SDK 文件/库。编译产物默认不入库。
9. **不夸大自动化能力。** 任何涉及图元修改、批量改层、属性写入、图符入库的能力，必须有对应 API 依据和 CAXA 2024 实机测试证据。
10. **保持操作简单。** 向用户说明下一步具体点哪里、做什么、预期看到什么；一次只要求用户完成最必要的操作。

## 7. 工作日志

### 2026-11-27｜建立跨对话交接

- 核对仓库和分支：`y2662151417/caxa-library-helper`，`feature/crx-native-plugin`。
- 核对远程分支 HEAD；确认上一笔远程提交是更新 `.gitignore`，提交 SHA 为 `813843d6eeee191854781c241e13adeec2444d8d`。
- 根据用户 GitHub Desktop 截图记录：本地仍有 16 个待处理文件，尚未提交；截图只显示了部分路径。
- 记录根目录和 `crx-native-plugin/` 两套源码目录并存的问题；尚未删除、移动或覆盖任何本地源码。
- 新增本文件，作为下一轮的接续入口和持续开发日志。
- 本次没有修改 C++ 源码，没有提交用户的 16 个本地文件，没有执行构建或 CAXA 实机测试。

## 8. 新对话可直接发送的指令

> 继续 CAXA CRX 原生插件开发。先读取仓库根目录 CRX_NATIVE_PLUGIN_HANDOFF.md 和 crx-native-plugin/docs/开发阶段说明.txt，检查 feature/crx-native-plugin 当前 HEAD 与本地 Changes。用户已确认方案 B：Python/Tk 保留界面、Excel 映射和流程控制；CRX 负责 CAXA 原生实体操作；AHK 只作必要的窗口激活和命令分发。当前源码命令包括 CAHELP、CAINFO、CALAYERS、CAENTITIES、CASELECT、CASETBYLAYER。最新代码已实现按 ObjectId 直接打开图层/线型记录、选择集只读检查，以及按源颜色索引筛选后修改目标层和 ByLayer 属性；但本轮代码尚未由用户本机 Release|x64 编译或 CAXA 2024 实测。下一步按本文件第 5 节统一验证，不要重做已通过步骤，不要丢弃或重置本地修改。所有改动只提交到 feature/crx-native-plugin，不得合并 main；每次实质性操作更新交接文件和阶段说明。

### 2026-11-30｜新对话恢复与远程仓库核查

- 重新完整读取本文件，按既定顺序先检查远程仓库，未修改任何 C++ 源码。
- 远程开发分支 `feature/crx-native-plugin` 当前 HEAD：`b0a1e3e3ab4dba33d6caa2e5d89912ef4aaaece4`；主分支 `main` 当前 HEAD：`1485f36417753f9165f107ad961163f217bf2fac`。未对主分支执行任何写操作。
- 读取开发分支完整 Git tree（tree SHA：`3a411817f8dc6972c520941a55c57121a6afefc3`）。远程树中没有 `CAXAHelper.sln`、`.vcxproj`、`crx-native-plugin/`、`src/CrxEntryPoint.cpp` 等 CRX 工程文件；当前远程仍保留原 Python/AHK 助手结构、原 README、CI 文件、`.gitignore` 和本交接文件。
- 复核远程 `.gitignore`：已包含 Visual Studio 缓存、Debug/Release/x64/Win32/Intermediate、对象文件、PDB、CRX 编译输出等忽略规则。
- 重新读取远程 `README.md`：确认该仓库原始主产品是 Python/Tk + AutoHotkey 的本地 CAXA 图库助手；README 明确禁止上传用户 EXB/DWG/DXF、图号/块名清单、数据库、模板及日志。CRX 原生插件仍是独立试验分支，不能混淆两者。
- 重新读取可访问的 `CrxEntryPoint.cpp` 会话附件：确认其中仍只有 CAHELP、CAINFO、CALAYERS 三个只读命令的代码。该附件不能证明本地根目录和子目录的两份源码相同，也不能证明当前 Visual Studio 正在使用哪一套工程。
- 本轮文件检索没有找到可读取的 `CAXAHelper.sln`、`CAXAHelper.vcxproj`、`CAXAHelper.cpp` 和 `StdAfx.h` 本地副本。GitHub Desktop 本地工作区和上次截图所示的 16 个 Changes 无法通过远程 GitHub 接口读取；其当前数量/内容需用户本机提供证据。
- 因此暂不能判定哪一套工程目录权威，也没有删除、移动、覆盖、提交任何本地文件。下一步需要用户提供本地工程文件（见新对话接续指令），再对比 `.sln`、`.vcxproj`、源文件及 SDK 路径。
- 本轮没有执行 Visual Studio 编译或 CAXA 2024 实机测试；没有宣称任何 CRX 功能通过验证。


### 2026-11-30｜检查用户上传的 CRX(1).zip

- 用户上传文件 `CRX(1).zip`（5,234,655 bytes）。使用 Python `zipfile` 读取，压缩包 CRC 检查通过；共 612 个条目，其中 556 个文件。
- 压缩包唯一顶层目录为 `CRX/`，内容结构为 `Doc/`、`Inc/`、`Lib/`、`ObjectCRX_Samples/`、`Wizard/`。包含 ObjectCRX 帮助文档、CRX 头文件、7 个 SDK .lib、官方示例工程及 VS2019 向导程序。
- 归档内可见 3 个 .sln（`crxInc.sln`、`ElipsJig.sln`、`CrxSamples.sln`）和 37 个 .vcxproj，均属于 SDK include 工程或 ObjectCRX 官方示例；没有 `CAXAHelper.sln`、`CAXAHelper.vcxproj`、`crx-native-plugin/`、此前截图中根目录/子目录的项目副本，也没有此前记录的开发阶段说明文件。
- 因此本次上传的是 **CAXA ObjectCRX SDK/示例包，不是 CAXAHelper 插件工程工作区**。不能据此比较用户工程根目录与 `crx-native-plugin/` 两套副本，也不能判断 Visual Studio 当前打开的项目路径。
- 本轮仅在压缩包内检查目录和文件清单，未将 SDK 解压进仓库、未复制或上传 SDK 头文件/库/向导、未修改任何 C++ 源码，也未触碰用户 GitHub Desktop Changes。
- 重要保护：该压缩包含 SDK 文档、头文件、静态库和可执行向导；不应提交到公开 GitHub 仓库或纳入插件源码发布包。开发时使用用户本机已安装的 SDK 路径即可。
- 下一步：请用户重新压缩其实际 Visual Studio 插件工程目录（应能看到 `CAXAHelper.sln` 和对应 `.vcxproj`，以及根目录与 `crx-native-plugin/` 两套待核对源码，如确实同时存在）。可保留工程源码、项目配置和说明文档；排除整个 SDK 安装目录、`Inc/`、`Lib/`、官方 Samples、SDK 安装程序、构建产物、真实图纸和本机数据。收到正确工程包后再比较路径、内容哈希和项目引用。


### 2026-11-30｜审查用户上传的 docs.zip（CAXA 助手工作区快照）

- 使用 Python ZIP 工具检查用户上传的 `docs.zip`；压缩包完整性检查通过，共 180 个归档条目。它不是单独的 docs 文件夹，而是包含原 Python/AHK 助手、CRX 插件工程、运行时、测试和文档的工作区快照。
- 压缩包中没有根目录 `CRX_NATIVE_PLUGIN_HANDOFF.md`；已从远程 `feature/crx-native-plugin` 分支重新读取本交接文件全文。远程文件仍是本开发线唯一交接入口。
- 压缩包同时包含仓库根目录和 `crx-native-plugin/` 子目录两套 CRX 工程：
  - 根目录与子目录的 `CAXAHelper.sln` 字节完全一致（各 922 bytes）。
  - 根目录与子目录的 `CAXAHelper.vcxproj` 字节完全一致（各 6,091 bytes）。
  - 两套 `CAXAHelper.cpp`、`StdAfx.cpp`、`StdAfx.h` 字节完全一致。
  - 两套 `CrxEntryPoint.cpp` 经文本解码和换行规范化后内容一致；根目录版本为无 BOM/LF，子目录版本为 UTF-8 BOM/CRLF（因此原始字节数和哈希不同）。
- 两份 `.vcxproj` 的配置一致：Debug|x64 使用 v143，Release|x64 使用 v142；均设置 `UseOfMfc=Dynamic`，CRX SDK 默认路径为 `E:\\caxacad\\2024\\CRX`，头文件/库目录分别指向该 SDK 的 `Inc` 与 `Lib`。本轮没有擅自更改工具集或 SDK 路径。
- 压缩包仅在 `crx-native-plugin/build/` 下包含构建产物：`build/x64/Release/CAXAHelper.crx`、`.exp`、`.lib`、`.pdb`，以及 `vc142.pdb` 和编译日志；根目录没有对应的 `build/`。结合用户此前 Visual Studio/资源管理器截图所示的工程路径和输出路径，**当前实际使用的工程应为 `crx-native-plugin/CAXAHelper.sln`，其项目文件为 `crx-native-plugin/CAXAHelper.vcxproj`**。这是基于路径和构建产物的判断，不是对根目录副本的删除授权。
- 根目录的 CRX 工程副本暂定为重复副本；在用户明确确认前，不删除、不移动、不覆盖根目录的 `src/`、`CAXAHelper.sln` 或 `CAXAHelper.vcxproj`。
- 压缩包包含 `.vs/`、`build/`、`.vcxproj.user` 和 Python `__pycache__/` 等本机状态/构建产物。这些文件不应作为源码提交到公开仓库；`.vcxproj.user` 也不应提交。
- 通过 GitHub 文件接口核验，远程 `feature/crx-native-plugin` 分支当前仍不存在根目录或 `crx-native-plugin/` 下的 `CAXAHelper.sln`、`.vcxproj` 和 CRX 源文件（读取返回 404）。因此用户工作区中的 CRX 工程文件尚未进入远程分支；本轮没有代替用户提交这些本地文件，也没有提交任何构建产物。
- 当前能力状态继续按证据区分：
  - 阶段 0：Hello1 示例在 CAXA 中加载并输出 Hello World，用户此前已报告完成。
  - 阶段 1：正式 CAXAHelper CRX 工程源码已建立，用户此前截图显示 Release|x64 构建成功并生成 `CAXAHelper.crx`；但尚无本轮可见证据证明该正式插件已在 CAXA 中加载并成功执行 CAHELP、CAINFO、CALAYERS。
  - 阶段 2 及之后：实体/图层查询、预览、批量修改、选择集、块操作和属性处理均未实现或未完成实机验证。
- 本轮仅检查归档和远程交接文件，没有修改 C++ 源码，没有执行 Windows 编译或 CAXA 实机测试，没有删除/移动任何工程文件，也没有提交用户本地工程文件。

#### 下一步

1. 将 `crx-native-plugin/` 作为当前实际开发工程；根目录副本先保留。
2. 先把该工程的源码、`.sln`、`.vcxproj` 和开发说明以经过筛选的源码文件形式纳入远程 `feature/crx-native-plugin`，排除 `.vs/`、`build/`、`.user`、日志及缓存。由于这些文件目前只存在于用户本地工作区/上传归档，执行远程新增前应先明确告知提交范围；不得误称它们已经在 GitHub。
3. 同步后，用户在 CAXA 2024 模块管理器中加载 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`，依次实测 `CAHELP`、`CAINFO`、`CALAYERS`，使用自制虚构测试图。将正式插件加载结果与 Hello1 示例结果分开记录。
4. 正式插件只读命令通过实机验证后，进入阶段 2：先实现图层/实体属性读取、统计和预览，再评估写操作；写操作必须有明确作用范围、预览/确认、撤销与失败处理，并先在图纸副本测试。


### 2026-11-30｜核对 ObjectCRX SDK 中与阶段 2 相关的官方接口

- 从此前用户提供的 ObjectCRX SDK 归档 `CRX(1).zip` 中读取官方示例源码与头文件；没有将 SDK 内容复制进仓库。
- 已核对的官方示例：
  - `ObjectCRX_Samples/Chapter02_BasicObjects/GetEntsOnLayer/CrxEntryPoint.cpp`：示范取得图层 ID、遍历模型空间块表记录、读取实体的 `layerId()`，并按实体类型转换。
  - `ObjectCRX_Samples/Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp`：示范图层表 `getLayerTable`、`has/getAt`、图层记录的颜色/线型/线宽读取，以及写入接口。示例中的写操作只作 API 参考，不能照搬到第一版只读功能。
  - `ObjectCRX_Samples/Chapter05_CRXed/SelectionSet/CrxEntryPoint.cpp` 与 `PubFunction.cpp`：示范 `crxedSSGet`、选择集长度/对象读取和释放。
- 已核对的 SDK 头文件声明：
  - `Inc/dbmain.h`：数据库的 `getLayerTable`、`getBlockTable`；`CRxDbEntity` 的 `layer()/layerId()`、`colorIndex()`、`linetype()/linetypeId()`、`linetypeScale()`、`lineWeight()`，以及对应 set 方法。
  - `Inc/dbsymtb.h`：图层表迭代器、图层表记录和块表记录迭代器接口；块表记录迭代器可取得实体。
  - `Inc/crxedcds.h`：交互选择集接口 `crxedSSGet`、`crxedSSLength`、`crxedSSName`、`crxedSSFree`。
- 阶段 2 的 API 路径已有官方样例和头文件依据：先从模型空间只读遍历实体，采集实体类型、图层、颜色、线型和线宽等属性，形成统计/预览；后续再评估用户选择集操作。
- 安全实现要求：只读扫描统一以 `CRxDb::kForRead` 打开数据库对象；逐项检查 API 返回状态和空指针；正确关闭对象、表和迭代器；不调用 set 方法、不保存/修改图纸。官方示例包含写操作和个别示例性代码，不应未经核对直接复制。
- 本轮只进行 SDK 示例/头文件核对和文档记录，没有修改 C++ 源码，没有编译或运行 CAXA，也没有宣称接口已在 CAXA 2024 实机通过。

#### 阶段 2 的实施顺序

1. 先在 CAXA 2024 中加载正式插件 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`，而不是此前已验证的 `Hello1.crx`；测试 `CAHELP`、`CAINFO`、`CALAYERS`。
2. 正式插件命令通过后，再新增独立只读命令进行模型空间实体属性扫描与汇总预览。
3. 用自制测试图核对实体数量、图层、颜色、线型和线宽；测试结果正确后，才进入选择集与写操作设计。


### 2026-11-30｜复核 GitHub 分支与本地 17 项变更

- 重新读取远程分支引用：feature/crx-native-plugin 当前 HEAD 为 0897e3efe5260ca99dece26d1b93755ba454ad88；相对 main 超前 6 个提交、落后 0 个提交。main 未被修改。
- 远程最新提交链中，最近几笔是 CRX SDK/工程检查记录和 ObjectCRX API 调研记录。当前远程仍没有正式插件工程源码文件；之前检查的 .sln、.vcxproj 和 crx-native-plugin/src/*.cpp 路径均不在远程树中。
- 用户最新 GitHub Desktop 截图显示当前分支仍为 feature/crx-native-plugin，Changes 显示 17 项，顶部显示有远程提交待拉取。截图时间与本次远程查询并非同一时刻，因此本机落后提交数应以用户点击 Fetch origin 后的界面为准，不在此推断。
- 对用户上传的 docs.zip 重新核对：正式工程位于 crx-native-plugin/ 子目录。根目录和子目录中的 .sln、.vcxproj、CAXAHelper.cpp、StdAfx.cpp、StdAfx.h 内容相同；两份 CrxEntryPoint.cpp 在去除 BOM、统一换行后内容相同。此前判断子目录是当前实际构建目录，仍以子目录为唯一拟纳入版本。
- 初次纳入远程分支时，仅保留以下 8 个正式工程文件：
  1. crx-native-plugin/CAXAHelper.sln
  2. crx-native-plugin/CAXAHelper.vcxproj
  3. crx-native-plugin/README_先看我.txt
  4. crx-native-plugin/docs/开发阶段说明.txt
  5. crx-native-plugin/src/CAXAHelper.cpp
  6. crx-native-plugin/src/CrxEntryPoint.cpp
  7. crx-native-plugin/src/StdAfx.cpp
  8. crx-native-plugin/src/StdAfx.h
- 不纳入 docs.zip、根目录重复的 .sln/.vcxproj/src、根目录原助手的说明文件、.vs/、build/、.vcxproj.user、编译产物、日志、缓存和 SDK 文件。没有删除或覆盖本地任何文件。
- 为避免远程新增文件与用户本地尚未提交的同路径文件产生 Git 冲突，本轮不通过 GitHub API 直接创建这 8 个文件。安全同步顺序为：用户先 Fetch/Pull 远程文档提交；随后在 GitHub Desktop 中只勾选上述 8 个子目录文件，提交并 Push；根目录重复副本和 docs.zip 保持未勾选。初始源码提交完成后，后续已跟踪文件可由助手直接在该分支修改，再由用户 Fetch/Pull 同步，无需反复下载完整工程。
- 当前没有修改 C++ 源码，没有创建插件源文件的远程提交，没有编译或 CAXA 实机测试。当前唯一待办是完成上述 8 个文件的初始纳入和远程同步。


### 2026-11-30｜正式插件工程首次提交并完成远程核验

- 用户在 GitHub Desktop 将正式工程的 8 个文件提交并 Push 到独立分支 `feature/crx-native-plugin`；提交信息为 `feat: add native CRX plugin project`。
- 远程提交 SHA：`3233a8f34ab50d3f7e8af86be698ff63fc34566c`；父提交为本交接记录提交 `5de00ac89b66adcaef17b751c956e69a6413719a`。
- 通过 GitHub 分支接口确认远程分支 HEAD 已指向上述提交；并逐个读取远程文件，确认以下 8 个路径全部存在且可正常读取：
  - `crx-native-plugin/CAXAHelper.sln`
  - `crx-native-plugin/CAXAHelper.vcxproj`
  - `crx-native-plugin/README_先看我.txt`
  - `crx-native-plugin/docs/开发阶段说明.txt`
  - `crx-native-plugin/src/CAXAHelper.cpp`
  - `crx-native-plugin/src/CrxEntryPoint.cpp`
  - `crx-native-plugin/src/StdAfx.cpp`
  - `crx-native-plugin/src/StdAfx.h`
- GitHub 返回的该提交文件清单恰好是上述 8 个新增文件；没有把根目录重复副本、`docs.zip`、构建产物或 SDK 文件纳入该提交。
- 本轮只完成远程提交核验和交接日志更新，没有修改 C++ 源码，没有执行本地 Windows 编译，也没有进行 CAXA 2024 实机测试。
- 当前远程工程已具备可直接修改的已跟踪源码路径。后续对这 8 个已跟踪文件的修改可以直接提交到 `feature/crx-native-plugin`，用户在 GitHub Desktop Fetch/Pull 即可同步，无须再次下载完整工程。
- 下一步严格按阶段顺序：用户在本机确认本地分支已 Push 同步后，加载正式插件 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`（不是 `Hello1.crx`），依次测试 `CAHELP`、`CAINFO`、`CALAYERS`。记录每条命令的实际结果；正式插件未通过这一步前，不新增实体扫描命令。


### 2026-11-30｜正式插件基础命令初步实测；加入 CAENTITIES 只读实体扫描

#### 用户实测反馈

- 用户在 CAXA 2024 中加载正式插件 `CAXAHelper.crx` 后，依次输入 `CAHELP`、`CAINFO`、`CALAYERS`，反馈三个命令“都有反应”。
- 用户截图可见 CAXA 状态栏出现图层相关信息；命令行完整输出因弹出速度较快而未被完整留存。
- 因此当前仅记录为**命令已被触发的初步烟雾测试**。尚未核对 CAINFO 的标题/路径内容，也未逐项核验 CALAYERS 的完整图层清单；不得将输出准确性标记为完全通过。

#### SDK API 复核

- 重新从用户上传的 ObjectCRX SDK 压缩包读取官方样例和头文件：
  - `ObjectCRX_Samples/Chapter02_BasicObjects/GetEntsOnLayer/CrxEntryPoint.cpp`
  - `Inc/dbmain.h`、`Inc/dbsymtb.h`、`Inc/dbid.h`、`Inc/crxdb.h`、`Inc/rxclass.h`
- 确认只读模型空间扫描所需接口：
  - `CRxDbDatabase::getSymbolTable(..., CRxDb::kForRead)`
  - `CRxDbBlockTable::getAt(CRXDB_MODEL_SPACE, ..., CRxDb::kForRead)`
  - `CRxDbBlockTableRecord::newIterator(...)`
  - `CRxDbBlockTableRecordIterator::getEntity(..., CRxDb::kForRead)`
  - 实体属性：`layerId()`、`colorIndex()`、`linetypeId()`、`lineWeight()`、`isA()->name()`
  - 图层/线型表记录通过 ObjectId 建立只读属性名称映射；`CRxDbObjectId` 在 SDK 头文件中定义了比较运算符，可用作 `std::map` 键。
  - 线宽枚举值：`kLnWtByLayer=-1`、`kLnWtByBlock=-2`、`kLnWtByLwDefault=-3`；其他数值单位为 1/100 mm。
- 官方 GetEntsOnLayer 示例使用写模式修改实体；本次实现没有照搬写模式，所有表和实体均以 `CRxDb::kForRead` 打开，未调用任何 set*/erase 方法。

#### 本轮远程源码修改

- 修改 `crx-native-plugin/src/CrxEntryPoint.cpp`，远程提交：
  - `883b651356499e80be633f576556775e2f69a4e6`
  - 新增命令 `CAENTITIES`，并将其加入 `CAHELP` 帮助输出和命令注册。
  - 读取当前活动图纸的模型空间实体；统计实体总数和按图层分布。
  - 最多逐项显示前 30 个实体的类型、图层、颜色索引/模式、线型名称、线宽模式/数值；其余实体只计数，限制命令行输出长度。
  - 同时显示包含实体的图层的默认颜色、线型和线宽。
  - 当前范围明确限制为模型空间；不递归块定义内部对象，不扫描布局空间。
  - 增加表/迭代器/实体的状态与空指针检查，并按只读方式打开对象。
- 修改 `crx-native-plugin/docs/开发阶段说明.txt`，远程提交：
  - `1e630c992d8d35a87c34be76a3f6c648243bed4f`
  - 记录 CAENTITIES 的功能范围、API 依据和待验证状态。
- 以上为 GitHub 远程源码修改；用户本机尚需 Fetch/Pull 才能取得最新代码。
- 本轮没有修改根目录重复工程，没有修改 `main`，没有删除任何用户文件，也没有提交 SDK、构建产物或图纸。

#### 验证状态与下一步

- **尚未完成本机编译验证。** 本环境无法运行用户 Windows 上的 Visual Studio/CAXA 编译链；不能声称新代码已经编译成功。
- 用户下一步：GitHub Desktop 对 `feature/crx-native-plugin` 执行 Fetch origin，再 Pull origin；用 `crx-native-plugin/CAXAHelper.sln` 打开正式工程，选择 `Release | x64`，重新生成。
- 生成成功后，在 CAXA 2024 模块管理器中重新加载新生成的 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`，运行 `CAHELP` 确认帮助中出现 `CAENTITIES`，再运行 `CAENTITIES`。
- 使用自制测试图验证。若当前图纸确实没有模型空间实体，输出 0 不代表程序失败；布局空间和块定义内部对象暂不在本命令范围。
- 用户需保留完整命令历史（CAXA 命令历史窗口/文本窗口）或截图；若发生编译错误，先提供错误列表和第一条错误，不继续增加功能。
- 只有 CAENTITIES 编译并实机运行通过后，才进入下一项选择集功能设计；暂不实现写操作、颜色归层、删除重线或块创建。


#### 2026-11-30｜CAENTITIES 源码静态复核与两项修正

- 静态复核新增扫描代码后，补充按 `CRxCmColor` 的颜色方法识别颜色模式：分别识别 ByLayer、ByBlock、TrueColor、ACI，避免仅凭颜色索引 0/256 将 RGB 真彩色误判为 ByBlock。
  - 提交：`95fecf9302dd0b269e32d5804b37fe7c40034e43`
- 补充图层表/线型表迭代器在返回异常状态但同时给出非空记录指针时的关闭处理，降低异常分支下的对象未关闭风险。
  - 提交：`b5373babc3348111f0bb37afb9c6af97779c9153`
- 已重新读取远程 `CrxEntryPoint.cpp`，确认颜色方法判断和记录关闭分支已进入远程源码。
- 这些是源码静态复核，不是编译或运行测试；当前仍**等待用户本机 Fetch/Pull、Release x64 编译和 CAXA 2024 的 CAENTITIES 实测**。


### 2026-11-30｜处理用户报告的 C++ 字符串编译错误

- 用户提供 Visual Studio 错误列表截图：CrxEntryPoint.cpp 报告 19 个错误、1 个警告；可辨认的主要错误为 C1057（宏展开意外结束）和多条 C2001（常量中有换行符）。截图中可见代码段不能单独证明根因。
- 按本交接规则重新读取远程 feature/crx-native-plugin 的完整 crx-native-plugin/src/CrxEntryPoint.cpp、StdAfx.h 和 CAXAHelper.vcxproj。远程源文件中第 15、17 行等字符串字面量的引号和括号闭合正常；文件为 UTF-8 文本且没有 UTF-8 BOM。项目原先未给 C++ 编译器显式指定源代码字符集。
- CAXAHelper.vcxproj 的 Debug|x64 与 Release|x64 两组 ClCompile 配置均新增 /utf-8 编译选项，避免 MSVC 按本机代码页 936 解释 UTF-8 源码；保留原有 v143/v142 工具集、MFC、SDK include/lib 和其他设置不变。
- 远程提交：85d927ec76cfe02e0ec2177babfd395c9878a117。
- 这是针对截图中 C4819 编码警告及 C2001/C1057 连锁解析错误的合理修复尝试；尚未有用户本机重新编译结果，不能确认这些错误已消失，也不能把编码问题认定为唯一根因。
- 本轮未修改 C++ 逻辑、未改 main、未删除或覆盖本地重复工程文件，也未执行 Windows 编译或 CAXA 实机测试。
- 下一步：用户在 GitHub Desktop 的 feature/crx-native-plugin 分支执行 Fetch origin → Pull origin；确认 Visual Studio 打开的解决方案完整路径为 E:\\CAXA助手\\caxa-library-helper\\crx-native-plugin\\CAXAHelper.sln，然后执行 Release|x64 重新生成。若仍报错，需提供错误列表中第一条 C2001 双击后定位的完整代码行，以及“输出”窗口中第一条 error C... 及其前后几行；同时确认编译的源文件完整路径确为 ...\\crx-native-plugin\\src\\CrxEntryPoint.cpp，不要继续随机截取代码。


### 2026-11-30｜修复 CAENTITIES 的实体颜色链接错误

#### 用户本机编译结果

- 用户在 Visual Studio「输出 → 生成」中提供了完整链接器输出：
  - LNK2019：无法解析 CRxDbEntity::color() const；
  - 随后 LNK1121：1 个无法解析的外部命令。
- 同一输出中仍有大量 C4828 编码警告；这些警告不是本次链接失败的直接原因。

#### SDK 证据核验

- 重新读取用户上传的 CRX.zip 中 CRX/Inc/dbmain.h 与 CRX/Lib/CrxDb.lib：
  - dbmain.h 的 CRxDbEntity 声明区确实声明了 color()、colorIndex() 和 entityColor()。
  - 但 CrxDb.lib 的导入符号表存在 ?colorIndex@CRxDbEntity@@QEBAGXZ，不存在 CRxDbEntity::color() 或 CRxDbEntity::entityColor() 对应导入符号。
  - CRxDbLayerTableRecord::color() 是图层记录接口，不能替代实体颜色接口。
- 因此这不是简单缺少整个 CrxDb.lib：实体 colorIndex() 已在导入库中导出，当前调用的 CRxDbEntity::color() 则没有对应导出符号。

#### 本轮修复

- 修改 crx-native-plugin/src/CrxEntryPoint.cpp：
  - 将实体颜色读取从 pEntity->color() 改为导入库实际导出的 pEntity->colorIndex()。
  - 按索引确认 0=ByBlock、256=ByLayer；1–255 仅标记为索引色，不判断是否为 TrueColor。
  - 明确注明该接口路径无法可靠区分 TrueColor，不再把实体颜色对象模式判断建立在未导出的函数上。
  - 其他实体扫描、图层统计、线型/线宽读取及只读行为保持不变。
- 修改 crx-native-plugin/docs/开发阶段说明.txt，同步记录实体颜色读取限制。
- 本次修复提交：`7ee0ece67203c5f8487149f35fd3f60fecf38225`；颜色标签准确性补充提交：`039cb0c267766d637947fafd0c716ca28d7afc9a`。
- 本轮所有修改仅提交到 feature/crx-native-plugin，不修改 main，不触碰根目录重复工程。

#### 静态核验与下一步

- 静态核验：源码不再调用 pEntity->color()；SDK 导入库中确认存在 CRxDbEntity::colorIndex() 符号。
- 尚未完成用户本机编译与 CAXA 实机验证；不能将本次静态修复称为已编译通过。
- 用户下一步：GitHub Desktop 对 feature/crx-native-plugin 执行 Fetch origin → Pull origin；确认打开的解决方案是 E:\CAXA助手\caxa-library-helper\crx-native-plugin\CAXAHelper.sln；选择 Release | x64，执行「生成 → 重新生成解决方案」。
- 若重新生成成功，再加载 E:\CAXA助手\caxa-library-helper\crx-native-plugin\build\x64\Release\CAXAHelper.crx，运行 CAENTITIES 验证。若失败，继续提供「输出 → 生成」中第一条 LNK/C 编译错误及上下文。
- 复核输出标签后，避免将 1–255 的颜色索引直接断言为 ACI：由于当前导出接口无法区分索引色与 TrueColor，输出标签调整为“索引色(真彩色未区分)”。


### 2026-11-30｜修正 SDK 头文件 GBK 与工程 UTF-8 的混合编码设置

#### 用户本机验证结果

- 用户已按上一轮提交重新生成 Release|x64，截图显示：1 个项目成功、0 失败、0 跳过，CAXAHelper.crx 已输出。
- 链接错误 LNK2019/LNK1121 已消失，说明实体颜色 API 链接修复通过本机编译验证。
- 仍有 C4828，警告位置为 CAXA SDK 的 `E:\caxacad\2024\CRX\Inc\dbsymtb.h`，提示当前源字符集为 65001（UTF-8）。

#### 编码根因核验

- 检查用户上传的 `CRX.zip`：`CRX/Inc/dbsymtb.h` 不是 UTF-8，而是可按 GBK/CP936 正常解码的头文件；警告偏移落在中文注释中。
- 上一轮在项目层面加入 `/utf-8`，使无 BOM 的 GBK SDK 头文件也被按 UTF-8 解码，因此引发 C4828。它不是 C++ 代码或链接失败，而是 SDK 头文件与工程源码编码不一致。

#### 本轮修正

- `CrxEntryPoint.cpp` 添加 UTF-8 BOM，使 MSVC 能按文件 BOM 识别该工程源文件中的中文。
- `CAXAHelper.vcxproj` 的 Debug|x64 与 Release|x64 均将 `/utf-8` 改为 `/source-charset:.936`：无 BOM 的 CAXA SDK 头文件按 GBK/CP936 解析；带 UTF-8 BOM 的工程源文件仍按 BOM 识别为 UTF-8。
- 其他源文件为 ASCII，无需转换；不修改或覆盖 CAXA 安装目录中的 SDK 文件。
- 文档同步记录混合编码处理方式。

#### 当前状态与下一步

- 上一轮的颜色 API 链接修复已由用户本机编译通过；本轮编码设置修正尚未经过用户本机编译验证。
- 用户 Fetch/Pull `feature/crx-native-plugin` 后，执行 Release|x64「重新生成解决方案」。预期是保持 1 成功、0 失败，并消除来自 `dbsymtb.h` 的 C4828；若 C4828 仍出现，需确认输出中的“当前源字符集”是否已变为 936，并提供第一条警告。
- 只有重新生成结果确认后，才进入 CAXA 2024 中加载插件和运行 `CAENTITIES` 的实机功能测试。

### 2026-11-30｜混合编码修复通过用户本机编译验证

#### 用户提供的最新编译结果

- 用户在 Visual Studio 2022 中选择 `Release | x64`，执行“重新生成解决方案”。
- 输出显示：1 个项目成功、0 失败、0 跳过；生成文件为 `E:\CAXA助手\caxa-library-helper\crx-native-plugin\build\x64\Release\CAXAHelper.crx`。
- 本次截图中的生成输出未出现此前的 C4828 警告；因此 `/source-charset:.936` 与 UTF-8 BOM 的混合编码设置已通过当前用户环境的编译验证。
- 这是编译验证，不等于 CAENTITIES 已在 CAXA 2024 中通过运行验证。

#### 当前状态

- Release|x64 编译：通过。
- SDK 头文件 C4828：本次输出未出现。
- 实体颜色 API 链接错误 LNK2019/LNK1121：本次输出未出现。
- 正式插件 `CAXAHelper.crx` 已重新生成。
- CAENTITIES 实机结果：待验证。

#### 下一步（不改源码）

1. 关闭并重新打开 CAXA 2024，避免旧版本插件仍驻留在进程中。
2. 在“加载应用”选项卡点击“模块管理器”，通过“指定文件”手动加载：`E:\CAXA助手\caxa-library-helper\crx-native-plugin\build\x64\Release\CAXAHelper.crx`。不要选择 `Hello1.crx`，暂不启用自动加载。
3. 在命令行运行 `CAHELP`，按 F2 打开命令历史，确认帮助中列出 `CAENTITIES`。
4. 运行 `CAENTITIES`，再按 F2 查看完整输出。使用自制测试图核对实体数量、图层、颜色索引、线型和线宽；不要用客户正式图纸做首次验证。
5. 若命令报错或输出异常，提供 F2 命令历史完整截图；若显示模型空间实体数为 0，先确认测试图中的图元是否位于模型空间，而不是布局空间或块定义内部。

#### 本轮范围

- 本轮只记录用户本机编译结果和下一步测试路径；未修改 C++ 源码、工程配置或构建产物。
- 没有进入选择集或写操作开发；必须先完成 CAENTITIES 实机验证。

### 2026-11-30｜CAENTITIES 首次实机运行导致 CAXA 闪退

#### 用户实测反馈

- 正式插件加载后，用户输入 `CAHELP` 有响应，说明插件命令组至少已成功注册并可调用。
- 用户按 `F2` 未观察到命令历史窗口；因此本轮没有取得 `CAHELP` 或 `CAENTITIES` 的完整命令行输出。F2 无响应暂不视为插件故障证据，后续改用 CAXA 界面中的命令窗口/命令历史入口获取输出。
- 用户随后输入 `CAENTITIES`，CAXA 2024 直接闪退。该命令目前判定为**实机运行失败**，不得继续在正式图纸或当前工作图上重复运行。

#### 源码与 SDK 对照检查

- 重新读取远程 `crx-native-plugin/src/CrxEntryPoint.cpp`。当前 `CmdCAEntities` 在输出第一条扫描进度信息之前，先后执行线型表遍历、图层表遍历、图层属性读取、块表/模型空间打开及实体迭代器创建。因此本次闪退发生点尚不能从用户描述确定，且当前代码缺少足够的分阶段诊断输出。
- 重新读取用户提供的 `CRX.zip` 中官方 `ObjectCRX_Samples/Chapter02_BasicObjects/GetEntsOnLayer/CrxEntryPoint.cpp`。官方示例支持“取得块表→取得模型空间记录→创建块表记录迭代器→逐项 getEntity→关闭实体→删除迭代器→关闭模型空间记录”这一基本迭代模式；示例没有实现本插件额外增加的线型表预扫描、图层属性映射和 `std::map<CRxDbObjectId,...>` 关联逻辑。
- 官方 `Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp` 也展示了图层记录读取 `color()`、`linetypeObjectId()`、`lineWeight()`，以及通过 `crxdbOpenObject` 读取线型记录的做法。
- 现有证据不足以认定是某一个具体 API 或对象关闭操作导致崩溃；不得把某一处猜测直接当作根因，也不在未定位前继续增加功能。

#### 当前状态

- `CAHELP`：用户确认有响应。
- `CAENTITIES`：用户确认导致 CAXA 闪退，标记失败并暂停使用。
- F2 命令历史：用户确认未响应，尚未取得命令输出。
- Release|x64 编译：此前已由用户确认成功；编译通过不代表该命令运行安全。
- 本轮未修改 C++ 源码，未改变任何图纸，未进入选择集或写操作阶段。

#### 下一步诊断顺序

1. 先确认发生闪退时打开的是新建空白图，还是含图框/实体的现有图纸；该信息用于判断是否与具体实体数据有关。
2. 后续源码诊断先把 `CAENTITIES` 缩减为严格对照官方样例的最小只读模型空间实体计数命令，不读取图层/线型映射，不访问实体颜色、线型、线宽或运行时类型信息。
3. 在最小计数命令通过 CAXA 2024 实机验证后，再逐项加入属性读取，每次只增加一个 API 调用并在命令输出中标记阶段；任何一步闪退即停止并回退该步。
4. 测试只使用新建的空白测试图或复制出来的虚构测试图；在 CAENTITIES 稳定前不进行任何写操作。
5. 解决 F2 的命令历史显示问题，必要时使用 CAXA 的命令窗口/菜单入口；不把 F2 作为继续诊断的前置条件。

### 2026-11-30｜用户确认空白图纸闪退；CAENTITIES 缩减为最小诊断版本

#### 用户反馈与判断边界

- 用户确认首次运行 CAENTITIES 时打开的是**新建空白图纸**。
- 这排除了“实体数量过多、复杂块结构或特殊图元是此次闪退必要条件”的解释；不能据此确认根因，也不能排除数据库/迭代器调用自身的问题。
- 原命令在输出第一条扫描信息前，先读取线型表和图层表并建立 ObjectId 映射；因此仅凭“空白图纸”仍无法确定具体崩溃位置。

#### 官方 SDK 对照

- 重新从上传的 CRX SDK 压缩包提取并阅读官方 `Chapter02_BasicObjects/GetEntsOnLayer/CrxEntryPoint.cpp`，并核对 `dbmain.h`、`dbsymtb.h`、`dbapserv.h`。
- 官方样例使用 `crxdbHostApplicationServices()->workingDatabase()` 获取当前数据库，随后按块表、模型空间记录、记录迭代器、实体读取的顺序工作。
- SDK 头文件确认 `getBlockTable(CRxDbBlockTable*&,...)`、模型空间 `getAt`、`newIterator` 和 `getEntity` 接口存在。
- 当前诊断代码按该最小顺序实现；官方样例原代码使用写模式改色，本诊断代码全部采用 `CRxDb::kForRead`，不照搬写操作。

#### 本轮代码改动

- 修改 `crx-native-plugin/src/CrxEntryPoint.cpp`：
  - CAENTITIES 删除原线型表扫描、图层表扫描、两套 `std::map` 映射、颜色/线型/线宽/实体类型读取。
  - 改为仅执行数据库服务 → 当前数据库 → 块表 → 模型空间 → 实体迭代器 → 实体读取。
  - 输出阶段 0—5 诊断标记和关键 API 状态码；只统计实体总数与读取失败数量。
  - 只读打开，不修改图纸。
  - CAHELP 帮助项改为“诊断版：只读统计模型空间实体数量”。
- 同步修改 `crx-native-plugin/docs/开发阶段说明.txt`，记录空白图纸实测信息、SDK 依据、当前诊断版范围和下一步验证要求。
- 仅在 `feature/crx-native-plugin` 分支工作；未改 `main`、未改根目录重复工程、未改项目配置、未触碰用户图纸或本机安装。

#### 验证状态

- 源码修改已提交到远程分支；本环境没有 Windows/MSVC/CAXA 2024，**未执行本机编译，未进行新诊断版实机验证**。
- 原完整版 CAENTITIES：实机失败，导致 CAXA 闪退，禁止继续使用。
- 最小诊断版 CAENTITIES：源码已更新，等待用户 Fetch/Pull、Release|x64 重新生成及空白图纸单次测试。
- F2 仍未解决；本次诊断不依赖 F2，用户只需观察底部命令区域最后可见的阶段标记。

#### 用户下一步

1. GitHub Desktop 切换至 `feature/crx-native-plugin`，执行 Fetch origin → Pull origin。
2. 确认 Visual Studio 打开的是 `crx-native-plugin/CAXAHelper.sln`，配置 `Release | x64`，执行“重新生成解决方案”。
3. 若编译成功，重新加载新生成的 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`（先卸载旧模块或重启 CAXA，避免旧 DLL/CRX 仍驻留）。
4. 在新建空白图纸中只运行一次 `CAENTITIES`。记录最后显示的阶段标记；即使输出 0 个实体也是正常结果。若闪退，不要重试，提供最后可见阶段或命令区域截图。
5. 只有最小诊断版通过后，才逐项恢复属性读取；每次只增加一组 API 并单独验证。



#### 诊断源码提交后的静态复核补充

- 提交后重新读取远程 `CrxEntryPoint.cpp`，发现诊断输出字符串的换行转义多写了一层反斜杠，且 CAHELP 中的命令说明未同步替换。
- 已立即修正为 C++ 标准的 `\\n` 转义，并将帮助说明更新为诊断版描述；同时移除诊断版本不再需要的 `dbcolor.h`、`rxclass.h` include。
- 该修正已另行提交；仍未进行 Windows/MSVC 编译或 CAXA 实机验证。


### 2026-11-30｜针对命令输出闪现增加 CAENTITIES 持久日志与结果对话框

- 用户确认最小诊断版命令均有触发响应，但命令区域文字闪现过快，F2 无法调出历史，未能看清任何阶段结果。此反馈不能证明阶段 5 已执行，也不能确认实体计数。
- 修改 `crx-native-plugin/src/CrxEntryPoint.cpp`：
  - 新增临时目录日志路径 `%TEMP%\\CAXAHelper_CAENTITIES.log`。
  - 每个诊断阶段通过 Win32 文件 API 追加日志，并在每条记录后执行 `FlushFileBuffers`。
  - 记录关键 API 调用前后阶段及状态码，便于 CAXA 异常退出后定位最后完成位置。
  - 正常完成或遇到可检测的 API 失败时，通过 Windows 消息框展示结果和日志路径。
  - 仅改变诊断信息的持久化/显示方式，不改变只读扫描范围，不加入图层或实体属性读取，不修改图纸。
- 同步更新 `crx-native-plugin/docs/开发阶段说明.txt`。
- 当前仍为待验证源码：未执行用户本机 MSVC 编译，未在 CAXA 2024 实机验证；不能声称消息框或日志已经成功运行。
- 用户下一步：Fetch/Pull `feature/crx-native-plugin`，Release|x64 重新生成；成功后在空白图纸运行一次 CAENTITIES。若正常，截图发送结果消息框；若闪退，打开资源管理器地址栏输入 `%TEMP%\\`，读取 `CAXAHelper_CAENTITIES.log` 最后几行。


#### 持久输出实现的静态复核修正

- 复读远程源码时发现 C++ 换行转义存在重复反斜杠；已修正日志 CRLF 与命令/消息框换行字符串。
- 该修正只涉及字符串转义；未进行本机编译或 CAXA 实机验证。


### 2026-11-30｜CAENTITIES 空白图纸诊断版实机通过

#### 用户实测结果

- 用户在 CAXA 2024 新建空白图纸中运行最新 CAENTITIES，收到 Windows 结果消息框。
- 消息框显示：
  - 执行完成；
  - 模型空间实体总数：0；
  - 读取失败数量：0；
  - 提供了 %TEMP%\CAXAHelper_CAENTITIES.log 日志路径。
- 该截图确认本次命令正常返回并弹出结果窗口；空图统计结果符合预期。
- 证据边界：空白图纸的模型空间迭代器没有实体，因此循环体内的 getEntity()、实体关闭和逐项 step() 路径尚未被实际执行。不能据此宣称非空实体读取已通过。用户尚未提供日志文件内容，本轮不对日志内部状态码作额外断言。

#### 当前阶段判断

- CAENTITIES 的诊断输出持久化：实机通过（结果弹窗可见）。
- 空模型空间统计：实机通过（0 个实体、0 个读取失败）。
- 非空模型空间逐实体读取：待验证。
- 实体类型、图层、颜色、线型、线宽等属性读取：尚未在当前诊断版中实现，不能恢复原先整套属性扫描逻辑。

#### 下一步（不修改源码）

1. 在当前新建图纸的模型空间中只绘制一条简单直线，避免添加圆、文字、尺寸或块。
2. 再运行 CAENTITIES。
3. 预期结果：模型空间实体总数为 1，读取失败数量为 0。
4. 将结果窗口截图发回。若数量不符或 CAXA 闪退，停止继续测试；必要时读取消息框给出的 %TEMP%\CAXAHelper_CAENTITIES.log。
5. 只有单实体读取路径通过后，才进入下一步：先恢复实体运行时类型读取（单一属性），编译并实测；通过后再逐项加入图层/线型/线宽/颜色读取。不得一次性恢复全部属性扫描。

#### 本轮操作范围

- 本轮只更新阶段说明和交接记录；没有修改 C++ 源码、项目配置或其他命令。
- 没有修改主分支，没有删除/移动用户本地文件，没有上传图纸或 SDK 文件。
- 本轮不需要用户 Fetch/Pull 或重新编译；下一步只是对当前已加载版本做一条直线的非空模型空间测试。


### 2026-11-30｜CAENTITIES 单实体读取实机通过

- 用户在模型空间绘制一条简单直线后运行 CAENTITIES；结果窗口显示实体总数 1、读取失败数量 0。
- 对照当前源码，只有 `getEntity()` 返回 `eOk` 且实体指针非空才会增加实体计数；因此确认至少一次真实实体读取成功。实体 `close()` 和迭代器 `step()` 随后执行，命令正常完成。
- 当前最小只读实体迭代诊断已通过空白图纸和单实体图纸两项实机测试；属性读取尚未恢复。
- 下一项待用户确认后，只增加实体运行时类型读取；先核对 SDK API/导出符号，再由用户本机编译并单独实测。
- 本轮仅更新两份文档，没有修改 C++ 源码、工程配置或 main 分支。


### 2026-11-30｜CAENTITIES 增加第一项实体属性：运行时类型读取

- 已核对用户上传 CRX SDK：`CRxDbEntity` 使用动态运行时类机制；`CRxObject::isA()`、`CRxClass::name()` 在对应头文件中声明，`Crx.lib` 中存在这两个导入符号；`CrxDb.lib` 中存在 `CRxDbEntity::isA` 以及 `CRxDbLine/Circle/Arc::isA` 导入符号。
- 已修改 `crx-native-plugin/src/CrxEntryPoint.cpp`：CAENTITIES 对前 30 个成功读取的模型空间实体调用 `isA()` 与 `name()`，显示运行时类型；超过 30 个只计数。结果消息框展示类型列表，日志记录关键 API 阶段。仍为只读。
- 已同步修改 `crx-native-plugin/docs/开发阶段说明.txt` 和本交接文档。
- 当前只完成 SDK 静态核对与源码修改，**尚未由用户本机编译，尚未在 CAXA 2024 实机验证**。
- 下一步：用户 Fetch/Pull 后，以 `Release | x64` 重新生成；加载 `E:\CAXA助手\caxa-library-helper\crx-native-plugin\build\x64\Release\CAXAHelper.crx`；在现有单直线测试图中运行 CAENTITIES。预期类型名为 `CRxDbLine`，但以实际返回值为准。
- 本轮仅改动 CRX 入口源码和两份开发文档；未改项目配置、`main` 分支或用户本地文件。


### 2026-11-30｜修正运行时类标识并扩展四项只读实体属性

- 根据用户实测，上一轮 `CRxClass::name()` 返回值在消息框显示异常字符串。核对 SDK 后改用 `CRxClass::m_lpszClassName` 作为规范窄字符类标识。
- 新增图层名称、颜色索引、线型名称、线宽读取；所有实体和符号表记录只读打开。
- SDK 头文件及 CrxDb.lib 对应导入符号已核对；不使用未导出的实体 color()，不加入未找到导入符号的 linetypeScale()。
- 最新源码尚未由用户本机编译，尚未在 CAXA 2024 实测。
- 下一步：用户同步最新 `feature/crx-native-plugin`，以 Release|x64 重新生成，在现有单直线测试图运行 CAENTITIES。不要更换测试图或添加新图元。


### 2026-11-30｜根据单直线实测修复图层/线型名称读取

#### 用户实测结果

- 用户在单直线测试图运行上一版 CAENTITIES，消息框显示：
  - 模型空间实体总数：1；
  - 读取失败数量：0；
  - 类型标识读取成功：1，类型为 `CRxDbLine`；
  - 颜色索引：255；
  - 线宽：随层（ByLayer）；
  - 图层名称读取成功：0；
  - 线型名称读取成功：0。
- 因此实体遍历、类型标识、颜色索引和线宽已取得实机证据；图层与线型名称查找尚未通过。不能把本轮属性读取整体标记为完成。

#### SDK 复核与修复

- 重新检查用户上传的 `CRX(1).zip`：
  - `dbsymtb.h` 声明 `CRxDbLayerTable::newIterator(CRxDbLayerTableIterator*&)` 和 `CRxDbLayerTableIterator::getRecord(CRxDbLayerTableRecord*&,...)`。
  - `dbsymtb.h` 声明 `CRxDbLinetypeTable::newIterator(CRxDbLinetypeTableIterator*&)` 和 `CRxDbLinetypeTableIterator::getRecord(CRxDbLinetypeTableRecord*&,...)`。
  - `CRxDbSymbolTableIterator::getRecordId()` 可读取当前记录 ID；`CRxDbObjectId::operator==` 可比较实体属性 ID 与表记录 ID。
  - `CrxDb.lib` 中存在上述强类型迭代器的 `newIterator/getRecord`、基类 `getRecordId`、ObjectId 比较运算符及数据库图层/线型表打开函数的导入符号。
  - `CRxDbLayerTable::cast` / `CRxDbLinetypeTable::cast` 由 SDK 动态类型声明宏提供。
- 修改 `crx-native-plugin/src/CrxEntryPoint.cpp`：
  - 移除旧的通用符号表名称查找辅助函数。
  - 新增图层和线型专用读取函数，使用强类型迭代器遍历记录 ID，匹配实体的 `layerId()` / `linetypeId()`，再调用强类型 `getRecord(kForRead)` 和 `getName()`。
  - 图层表和线型表仍只读打开；实体和表记录均只读打开并关闭；不调用任何图纸修改 API。
  - 增加表类型转换、迭代器创建、记录 ID、记录打开和名称读取的状态日志。
- 本次代码提交：`5e0eadfa7bd16356661d55b8b86f80c00dde513d`（父提交为 `e404c341c1ec64971c6d02ce4b4c72b0fb02e861`）。

#### 验证边界与下一步

- SDK 头文件和 `CrxDb.lib` 导入符号已静态核对；源码已提交远程开发分支。
- 当前没有用户本机 MSVC/CAXA 环境，**该修复尚未编译，尚未在 CAXA 2024 实测**。
- 用户下一步只需 Fetch/Pull `feature/crx-native-plugin`，以 `Release | x64` 重新生成，重新加载新 CRX，并在原单直线测试图运行一次 CAENTITIES。
- 核对图层名称和线型名称是否不再显示“无法读取图层/无法读取线型”；类型、颜色索引和线宽作为回归项一并确认。若仍失败，提供 `%TEMP%\\CAXAHelper_CAENTITIES.log` 内容，以本轮新增状态码继续定位。
- 不需要重画直线，不需要新增图元；本轮仍为只读诊断。

#### 本轮操作范围

- 只修改 `crx-native-plugin/src/CrxEntryPoint.cpp` 和本交接文档；开发阶段说明随后同步。
- 只提交到 `feature/crx-native-plugin`；未修改 `main`，未修改项目配置，未删除或覆盖用户本地文件，未上传 SDK 或图纸。


### 2026-11-30｜进一步修正图层/线型表打开方式与 ObjectId 定位

#### 用户实测结果

- 用户最新截图确认上一版强类型迭代器修复后，单直线仍为：实体数 1、读取失败 0、类型 `CRxDbLine`、颜色索引 255、线宽 ByLayer；图层名称和线型名称读取成功数仍均为 0。
- 因此提交 `5e0eadfa` 的强类型迭代器实现没有解决问题，不标记为通过。

#### 本轮 SDK 核对

- `CRX/Inc/dbmain.h` 同时声明两套数据库表打开重载：
  - `getLayerTable(CRxDbSymbolTable*&,...)` 与 `getLayerTable(CRxDbLayerTable*&,...))；
  - `getLinetypeTable(CRxDbSymbolTable*&,...)` 与 `getLinetypeTable(CRxDbLinetypeTable*&,...))。
- `CRX/Lib/CrxDb.lib` 中确认存在两个强类型重载的导入符号。
- `CRX/Inc/dbsymtb.h` 声明 `CRxDbSymbolTableIterator::seek(CRxDbObjectId)`；`CrxDb.lib` 中存在对应导入符号。
- 图层/线型派生迭代器各自声明同名 `seek(record*)`，会隐藏基类重载的名字查找；因此源码通过 `static_cast<CRxDbSymbolTableIterator*>(pIter)->seek(targetId)` 显式调用基类 ObjectId 版本。
- `CRxDbLayerTableIterator::getRecord`、`CRxDbLinetypeTableIterator::getRecord`、对应 `getName` 以及数据库强类型表打开函数均有 SDK 导入符号。

#### 本轮源码修改

- 修改 `crx-native-plugin/src/CrxEntryPoint.cpp`：
  - 不再以 `CRxDbSymbolTable*` 接收表对象后 cast；
  - 改为直接调用数据库强类型 `getLayerTable(CRxDbLayerTable*&)` 和 `getLinetypeTable(CRxDbLinetypeTable*&)`；
  - 名称查询不再遍历并比较每一条记录 ID，改为通过符号表迭代器基类的 `seek(ObjectId)` 精确定位；
  - 再使用派生迭代器的强类型 `getRecord(kForRead)` 与记录 `getName()`；
  - 日志分别记录强类型表打开、迭代器创建、ObjectId seek、记录打开和名称读取的状态码；
  - 仍然只读打开，不修改图纸。
- 最新源码提交：`cd93a2fc3ecfa0bea6b4b1a77a9031e725dfff97`。

#### 验证边界与下一步

- 本轮只完成 SDK 静态核对与源码提交；当前没有 Windows/MSVC/CAXA 2024 环境，**尚未编译或实机验证**。
- 暂不要求用户立即再编译。待集中开发批次完成后，再统一 Fetch/Pull、Release|x64 重新生成和实机验证。
- 后续统一验证仍需确认图层/线型名称读取成功，并回归确认实体数量、类型、颜色索引和线宽。


### 2026-11-30｜按方案 B 推进 CRX 原生实体操作接口

#### 架构确认
- 用户确认采用方案 B：Python/Tk 保留悬浮窗、Excel 图号/正式块名映射、配置和流程控制；CRX 负责 CAXA 内部实体/图层/线型/颜色/线宽等原生数据库操作；AHK 只保留窗口激活和命令分发。
- 该决策已确认，但 Python/AHK/CRX 之间的正式通信协议尚未实现。本轮先完成 CRX 引擎接口，不修改 Python 助手，不覆盖现有 UI 和映射。

#### SDK 核对
- 从用户上传的 CRX SDK 官方示例 ObjectCRX_Samples/Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp 核实 crxdbOpenObject(pLinetypeRecord, linetypeObjectId, CRxDb::kForRead) 后调用记录 getName() 的方式。
- dbmain.h 声明实体 layerId()/linetypeId()、数据库对象打开函数、实体 setLayer/setLinetype/setColor/setColorIndex/setLineWeight 等接口。
- crxedcds.h 与 Chapter05 SelectionSet 官方样例核实 crxedSSGet、crxedSSLength、crxedSSName、crxedSSFree 以及输入函数。
- 静态导入符号核对：CrxDb.lib 有 crxdbOpenCRxDbObject、图层/线型记录 getName、实体 setLayer、setLinetype、setColor、setColorIndex、setLineWeight、CRxCmColor::setColorMethod；CrxEdApi.lib 有选择集 API、crxedGetInt、crxedGetStringB。
- 明确不调用未确认导出的 CRxDbEntity::color() getter 或 CRxCmColor::isNone()；CAENTITIES 继续显示原始 colorIndex。

#### 源码修改与提交
- crx-native-plugin/src/CrxEntryPoint.cpp：
  - 图层和线型名称读取改为根据实体 ObjectId 直接打开对应记录，避免此前失败的 iterator seek 路径。
  - 新增 CASELECT：人工选择实体后只读统计和读取属性。
  - 新增 CASETBYLAYER：输入源颜色索引（1-254）和已存在目标图层，人工选择处理范围；只修改选集中 colorIndex 匹配的实体；确认后设置目标图层、颜色/线型/线宽随层。
  - 写操作按实体读取原图层、线型、线宽和源 ACI 颜色索引；失败时尝试逐项回滚并统计回滚不完整情况。
  - 不自动保存，不修改块内嵌套子实体，线型比例保持原值。源颜色索引 255 被拒绝，因为用户此前测试中 ByLayer 实体的原始索引返回 255。
  - CAHELP 同步列出新命令。
- crx-native-plugin/docs/开发阶段说明.txt：更新方案 B 职责分工、命令清单、API 依据、未验证状态和下一步测试步骤。
- crx-native-plugin/README_先看我.txt：更新命令说明和写操作安全步骤。
- 本轮提交：
  - 56d0defa6ff1f311727d9df170c72879fe10efca：直接按 ObjectId 打开图层/线型记录，新增 CASELECT 和初版 CASETBYLAYER。
  - 454da065e700b47c013e5df30cfef54578c16775：移除未确认导出的实体颜色 getter。
  - 70fd7028926f80b8169f49402d8fd0f00910fc69：增加源颜色索引筛选和颜色索引回滚。
  - 78a8d62d17af783e664428af1fbe730b50d2c04e：同步 CAHELP 和运行日志说明。
  - d23358f527f8438b4209d35b2733c3db8b744200：更新开发阶段说明。
  - 70d048f13a4b3d6e3b1d911212f704248157ce29：更新插件 README。

#### 验证边界
- 当前完成源码修改和 SDK 静态 API/导入符号核对。
- 尚未由用户本机 Visual Studio Release|x64 编译；尚未在 CAXA 2024 实机加载和运行。
- CAENTITIES 的 ObjectId 直接打开记录路径尚未验证；CASELECT 选择集 API 尚未验证；CASETBYLAYER 写操作及回滚尚未验证。
- CASETBYLAYER 只能先在自制临时图/副本测试；不要对公司真实图纸运行。

#### 下一步
- 按本文件第 5 节一次性完成 Fetch/Pull、Release|x64 重新生成、重新加载 CRX、CAENTITIES/CASELECT 回归和 CASETBYLAYER 临时图测试。
- 上述通过后，再把 Python Excel 映射的源颜色与目标图层参数接入 CRX；不重写 Python 界面，不让 AHK 负责核心实体修改。



### 2026-11-30｜CRX 源码静态一致性检查

- 重新从远程 feature/crx-native-plugin 读取 crx-native-plugin/src/CrxEntryPoint.cpp；当前文件 blob SHA：bccfc4e26eafe57faad64153748146ea85243433。
- 源码结构检查全部通过：包含 crxedcds.h；图层/线型名称使用 crxdbOpenObject 按 ObjectId 打开记录；选择集读取和释放函数均存在；源颜色范围为 1-254；写入前按 colorIndex 精确匹配；修改前二次确认；存在原颜色索引回滚；CASELECT/CASETBYLAYER 均已注册；不再调用 iterator seek，也不调用未确认导出的 CRxDbEntity::color() 和 CRxCmColor::isNone()。
- 对用户上传 SDK 静态核对的导入符号再次检查：CrxDb.lib 中本轮使用的对象打开、记录 getName、实体 setLayer/setLinetype/setColor/setColorIndex/setLineWeight、CRxCmColor::setColorMethod、图层表 has 均存在；CrxEdApi.lib 中选择集及用户输入函数均存在。
- 上述检查只是源码结构和 SDK 导入符号检查，不等于 MSVC 编译或 CAXA 运行通过。
- 本轮开始前开发分支 HEAD 为 fbfa4a52ca6f6d998c368c13c1175dfc0e36c6e5；本日志提交后 HEAD 再次更新。
- 当前剩余关键风险：CRX 代码仍需用户本机 Release|x64 编译；CAENTITIES 的直接 ObjectId 读取、CASELECT 选择集和 CASETBYLAYER 写入/回滚均需 CAXA 2024 实机验证。首次写操作必须在自制临时图中进行。


### 2026-11-30｜续接 SDK 头文件审查并修正工程构建配置

#### 头文件和官方样例核对
- 重新读取 SDK 压缩包中的 CRX/Inc 原始头文件。StdAfx.h 未直接包含 dbmain.h；dbsymtb.h 自身包含 dbmain.h，因此此前类型声明可通过传递包含获得。
- 为明确源文件直接依赖，在 CrxEntryPoint.cpp 显式增加 dbmain.h；并显式包含 stdio.h，为 sprintf_s 提供直接声明。
- dbmain.h 核对了 CRxDbEntity 的 colorIndex/layerId/linetypeId/lineWeight 读取接口、setColor/setColorIndex/setLayer/setLinetype/setLineWeight 修改接口，以及 crxdbOpenCRxDbEntity/crxdbOpenObject/crxdbGetObjectId。
- dbsymtb.h 核对 CRxDbLayerTable::has(const CxCHAR*)、图层/线型记录类、符号表记录 getName(CxCHAR*&)。
- crxedcds.h 核对选择集与输入函数声明；Chapter05 SelectionSet 官方样例与 CASELECT/CASETBYLAYER 的调用顺序一致。
- Chapter04 OperateLayer 官方示例确认：按 ObjectId 调用 crxdbOpenObject 打开线型记录，getName 返回的 CxCHAR* 使用 free() 释放。
- LineWeight 枚举在 SDK 中定义 ByLayer=-1、ByBlock=-2、ByLwDefault=-3，具体数值以 1/100 mm 为单位；当前格式化换算与头文件注释一致。

#### 源码与项目配置更新
- CrxEntryPoint.cpp 显示 CASETBYLAYER 预检无法读取的对象数量，避免只显示匹配数而隐藏不可读对象。
- CAXAHelper.vcxproj 原先 Debug 为 v143、Release 为 v142，WindowsTargetPlatformVersion 为 10.0。根据用户此前确认的 VS2022 本机环境，现统一 Debug/Release 为 v143，并固定 Windows SDK 10.0.22621.0。
- 不修改 SDK Include/Lib 路径、MFC 动态链接、运行库和输出目录。
- README 已同步 v143/SDK 版本要求，并修正“当前命令仅只读”的过期说明：CASETBYLAYER 是写操作，首次只能在临时图/副本测试。
- 写操作失败后的恢复是逐属性补偿恢复尝试，不是已经验证的数据库事务，也不保证所有异常情况下都能完全恢复。

#### 本轮提交
- 4678837392e1e61c38b15a3063ef876d4e6e9213：stdio 声明与预检失败数显示。
- 805cc1f8e35cdfced6e02dd4a7769e7cef29ab60：VS2022 v143 与 Windows SDK 10.0.22621.0。
- 267552159b9492f4cabbc50dc03bf9e6698a00f8：显式 dbmain.h。
- f1d10e082aa1ad1b99d22c13c148e64cb179bc74：README 编译配置和安全边界。
- 473221c7c0149f6a1dd0f7642d2023a75c42655e：开发阶段说明更新。

#### 验证状态
- SDK 头文件签名和官方示例调用方式已静态核对；项目 XML 已更新。
- 仍未执行用户本机 MSVC Release|x64 编译，未加载 CAXA 2024 实测。下一步先同步远程分支，再集中编译；编译通过后先测 CAENTITIES 和 CASELECT，最后仅在自制临时图测试 CASETBYLAYER。
- 当前远程提交不等于用户本地已同步；用户需在 GitHub Desktop 对 feature/crx-native-plugin 执行 Fetch origin → Pull origin。



### 2026-11-30｜选择集无匹配结果提示补充

- CASETBYLAYER 在预检阶段没有匹配对象时，原提示只说“没有颜色索引为 X 的实体”，没有区分读取失败的对象。
- 现改为同时显示选择集总数、预检无法读取数，以及其余可读取对象中没有指定颜色索引的结果；不执行任何写操作。
- 提交：f21198b3fd68a270c9e2d20fbc0fd7f30eb55b01。
- 开发阶段说明同步提交：eebb5dc6178a3048aea262fef3b56910986117b2。



### 2026-11-30｜明确 CASETBYLAYER 的非原子批处理边界

- 复核当前写入循环：每个实体 setter 失败时，只对该实体尝试恢复原图层、线型、线宽和 ACI 颜色索引；已成功处理的前序实体不会因后续实体失败而自动整体回滚。
- 因此 CASETBYLAYER 不是数据库事务，也不是整批原子操作。文档现明确标注逐实体 best-effort 补偿恢复，不能保证所有异常情况下完全恢复。
- README 与开发阶段说明已同步；本轮只补充操作边界说明，没有扩大写操作范围。
- 提交：e205021da2f5e62a781c5556187beec005f3644d（README）；48f021aa0eb0144e0f6be1954603bb25042325ed（阶段说明）。



### 2026-11-30｜将非原子写入边界直接告知操作人员

- CASETBYLAYER 的二次确认框新增提示：逐实体处理，不是整批原子事务；后续对象失败不会自动撤销先前已成功修改。
- 结果消息将“失败/已回滚”改为“失败（未修改/已尝试恢复）”，将“回滚不完整”改为“恢复不完整”，避免误导。
- README 和开发阶段说明同步此限制。
- 提交：e387809a4af17ea38aa4179e9ff81641066d75d8（源码）；87b1006caa42424694241e459248f3cd670b9e59（阶段说明）；0d8f50bbc41069e02c98b830e89b699e42ab9abb（README）。



### 2026-11-30｜CALAYERS 堆损坏定位：一次性绕过名称缓冲区释放

#### 用户实测日志
- 用户提供的 `%TEMP%\\CAXAHelper_CALAYERS.log` 最后记录为：`layer record getName status: 0`、`Layer name copied to CString`。
- 尚未出现 `Layer name buffer released`，因此异常发生在名称复制完成之后、下一条日志写入之前；当前代码中的下一项操作是 `free(pLayerName)`。
- 但不能据此认定 `free()` 用法错误：此前已核对用户上传的 ObjectCRX SDK 官方样例 `ObjectCRX_Samples/Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp`，其同样将 `getName(CxCHAR*&)` 返回值复制后使用 `free()` 释放。SDK 头文件为 `dbsymtb.h`，不是 `crxdbsymtb.h`。

#### 本轮诊断调整
- 为区分“释放动作触发/暴露堆损坏”与后续颜色读取/记录关闭等阶段，CALAYERS 暂时跳过 `free(pLayerName)`，并写入明确日志标记。
- 这是一次性诊断版本，会暂时保留每条图层名称缓冲区；仅允许在空白/自制测试图中运行一次，测试后必须恢复正确的释放逻辑。该改动不是最终内存管理方案。
- 不改变 CAHELP、CAINFO、CAENTITIES、CASELECT、CASETBYLAYER 或工程工具集配置。

#### 用户下一步
1. 同步 `feature/crx-native-plugin` 最新提交。
2. 使用现有 VS2022 + v142 + Release|x64 配置重新生成。
3. 重新加载新 CRX，在空白/自制测试图中只运行一次 CALAYERS。
4. 若仍闪退，不要重试；读取日志最后 20 行。若不闪退，发送结果窗口和日志，以确认是否越过颜色读取、记录关闭、迭代器删除及图层表关闭。
5. 根据结果决定下一处单变量诊断；确认后恢复释放逻辑，不把临时内存泄漏保留在正式版本。

#### 当前判断边界
- `0xc0000374` 表示堆损坏；最后日志将排查范围缩小到名称复制后的释放边界，但 Windows 可能在释放时才检测到更早发生的堆破坏。
- 官方样例支持 `free()` 的使用，因此本轮绕过仅用于隔离故障，不代表已证明释放函数不匹配。


### 2026-11-30｜CALAYERS 第三版诊断实机通过（跳过名称缓冲区释放）

#### 用户实测结果
- 用户本机 VS2022 使用现有 v142、Release|x64 配置重新生成成功：1 成功、0 失败。
- 用户重新启动 CAXA 2024 并加载新生成的 CAXAHelper.crx 后，依次运行 CAHELP、CAINFO、CALAYERS，三个命令均正常，CAXA 未闪退。
- CALAYERS 结果窗口显示：图层记录总数 13，读取失败记录数 0；13 条图层名称和颜色索引均已显示。
- 与前一版最后日志停在 `Layer name copied to CString` 对照，本版跳过 `free(pLayerName)` 后完整执行成功。这使名称缓冲区释放边界成为当前首要嫌疑点，但尚不能证明 free() 本身用法错误：此前已记录 SDK 官方样例同样使用 free()，也不能排除更早的堆破坏恰在释放时被检测到。

#### 当前诊断代码的限制
- 本版将返回指针置空而不释放，属于临时诊断绕过；13 个图层的名称缓冲区因此未释放。不得将此版本作为最终正式版本长期使用，也不要反复运行以累积泄漏。
- 用户项目 Release 配置当前为 v142 + MultiThreadedDLL (/MD)，MFC 动态链接；Debug 为 MultiThreadedDebugDLL (/MDd)。本条仅记录工程配置，不能据此单独判定堆损坏原因。

#### 下一步
1. 暂停再次运行 CALAYERS，不要求用户继续重复测试。
2. 回到 SDK 原始头文件与官方 OperateLayer 样例，核实 `getName(CxCHAR*&)` 的所有权/分配器约定，以及样例所在工程的运行库配置；重点确认返回缓冲区是否必须由同一 CRT/模块释放，或 SDK 是否提供专用释放函数。
3. 只有找到可由 SDK 头文件、官方样例或导入符号支持的释放方式后，才修改正式释放逻辑。
4. 移除临时跳过释放的代码，保留逐阶段日志；重新 Release|x64 编译，并在用户确认后做一次实机回归。
5. 若 SDK 没有可证实的替代释放方式，再设计受控对照诊断；不能直接把内存泄漏作为永久修复。

#### 当前状态
- CALAYERS 的读取逻辑：实机通过（13 条记录，0 读取失败）。
- CALAYERS 的名称缓冲区释放：尚未解决；跳过释放后不再闪退。
- CAHELP、CAINFO：本次回归正常。
- 其他实体读取、选择集与写入功能的验证状态不因本次结果改变。


### 2026-11-30｜CALAYERS 内存释放修复候选版：改用 CAXA CRX 分配器

#### 对已上传 SDK 压缩包 CRX(2).zip 的直接核查
- `CRX/Inc/dbsymtb.h` 第 579、904 行声明 `virtual CDraft::ErrorStatus getName(CxCHAR*& pName) const;`；旁边注释掉的 const 指针重载并非当前接口。头文件没有写明输出缓冲区所有权，也没有提供 getName 的实现。
- `CRX/Inc/crxmem.h` 声明 CAXA 导出的 `crx_malloc(size_t)` 与 `crx_free(void*)`；`crxDefine.h` 将 `acad_free` 映射到 `crx_free`。
- SDK 的 `CRX/Lib/CrxDb.lib` 导入符号同时包含 `CRxDbLayerTableRecord::getName(CxCHAR*&)`、`CRxDbLinetypeTableRecord::getName(CxCHAR*&)`、`crx_malloc` 和 `crx_free`，这些符号来自同一 CrxDb.dll。它不能直接证明 getName 内部具体调用 crx_malloc，但支持释放时使用 CAXA 数据库模块的配套分配器，而不是插件 CRT 的 `free()`。
- 官方 OperateLayer 示例确实使用 `free()`，但示例并未解释所有权约定；示例和当前插件均为 Release x64、v142、`/MD`，因此目前没有证据支持“项目 CRT 运行库配置不一致”这一解释。
- `crxmem.h` 注释说明其通用分配函数已被新 buffer API 取代；`crxutmem.h` 的 `crxutDelBuffer/crxutDelString` 是与 `crxutNewBuffer/crxutNewString` 配对的编辑器缓冲区 API。现有 SDK 内容没有证据证明 getName 输出由该 API 分配，因此不擅自用它释放 getName 缓冲区。

#### 本次源码改动
- CALAYERS：去掉临时泄漏式绕过，改为 `crx_free(pLayerName)`，并在释放前后记录日志。
- CAReadLayerNameById：`free(pName)` 改为 `crx_free(pName)`。
- CAReadLinetypeNameById：`free(pName)` 改为 `crx_free(pName)`。
- 显式包含 `crxmem.h`；未改工具集、运行库、其他命令流程。

#### 证据边界与实机验证
- 这是依据 CAXA SDK 导出内存管理 API 作出的最有根据的修复候选，不是已从 getName 二进制实现中直接证明的所有权结论；SDK 压缩包没有 CrxDb.dll 本体，只有头文件和导入库。
- 必须先 Release|x64 编译。若链接通过，再在空白测试图中仅执行一次 CALAYERS。成功且日志出现 `After crx_free(layer name)` 才能确认释放边界已通过；如闪退，停止重试并保留最新日志，不能把此候选当成已修复。
- CAReadLayerNameById/CAReadLinetypeNameById 的改动需待后续 CAENTITIES 实机验证，不应因 CALAYERS 通过而视为已验证。


### 2026-11-30｜crx_free 修复候选版 Release x64 编译通过

- 用户实机截图确认：VS2022，Release|x64，全部重新生成 1 成功、0 失败，耗时约 4.380 秒。
- 新生成产物：`crx-native-plugin/build/x64/Release/CAXAHelper.crx`。
- 本次源码已将 CALAYERS 的临时跳过释放改为 `crx_free(pLayerName)`，并将图层名称、线型名称辅助函数中的 `free(pName)` 改为 `crx_free(pName)`。
- 编译通过仅证明声明和链接通过，尚未证明运行时释放正确。下一步仅在 CAXA 2024 空白测试图中重新加载新 CRX，执行一次 CALAYERS；确认日志出现 `Before crx_free(layer name)` 与 `After crx_free(layer name)`，并且读取13条图层、无闪退。若闪退停止重试并保留最新日志。
- CALAYERS 通过后，图层/线型名称辅助函数的改动仍需后续 CAENTITIES 实机验证。


### 2026-11-30｜crx_free 候选版实机测试失败（CAXA 直接闪退）

- 用户反馈：拉取并重新生成 `crx_free` 候选版后，执行 CALAYERS 直接闪退。
- 因此 `crx_free` 方案目前未通过实机验证，不能作为修复结论；立即停止再次运行 CALAYERS，不要反复加载或测试。
- 当前源码在释放点前后分别写入日志：`Before crx_free(layer name)`、`After crx_free(layer name)`。最新 `%TEMP%\\CAXAHelper_CALAYERS.log` 的最后一行可判断是否在该释放调用附近退出，但若日志停在 Before，也不能单凭此证明 crx_free 的契约错误，仍需考虑此前堆破坏。
- 下一步只收集本次最新日志全文/最后 30 行；重点确认最后一条是否为 `Before crx_free(layer name)`，以及是否出现 `After crx_free(layer name)`。在日志核对前不再改代码、不改变运行库、不切换释放函数。
- 已知事实：此前跳过释放的诊断版读取13个图层且不闪退；当前改为 `crx_free` 后闪退。两次对照表明释放操作/其时机与故障高度相关，但仍不足以判定正确释放器。


### 2026-11-30｜进一步核查：getName 字符串应优先验证 crxutDelString

#### SDK 原始文件的直接证据（CRX(2).zip）
- `CRX/Inc/crxChar.h` 第26行：`typedef wchar_t CxCHAR;`。
- `CRX/Inc/crxutmem.h` 第37–44行：提供 `crxutDelString(char*&)` 与 `crxutDelString(wchar_t*&)`，两者都转调 `crxutDelBuffer`；本项目的 `CxCHAR*` 实际匹配 wchar_t 重载。
- `CRX/Inc/crxutmem.h` 第19–25行：`crxutNewString` 与 `crxutDelBuffer` 构成 SDK 自己的字符串/缓冲区 API。
- `CRX/Inc/crxDefine.h` 第271行：`acutDelString` 明确映射到 `crxutDelString`。同文件第705–706行另将 `acad_malloc/acad_free` 映射到 `crx_malloc/crx_free`，两组是不同 API。
- `CRX/Inc/crxmem.h` 第15–17行明确称通用 `crx_malloc/crx_free` 已 deprecated，推荐改用新的 buffer API。
- `CRX/Lib/CrxEdApi.lib` 中可检出 `crxutDelBuffer` 导入符号；项目已链接 `CrxEdApi.lib`。所以 `crxutDelString` 的底层释放入口在当前 SDK 链接配置中可用。
- `dbsymtb.h` 的 getName 输出参数为 `CxCHAR*&`，但头文件未明确记载所有权；官方 OperateLayer 示例用 `free()`，与 SDK 中新式字符串 API 并不完全一致。故 crxutDelString 是比 crx_free 更符合 SDK 字符串 API 设计的下一项验证候选，仍需实机确认，不能先验保证。

#### 本轮源码调整
- 显式包含 `crxutmem.h`。
- CALAYERS：`crx_free(pLayerName)` 改为 `crxutDelString(pLayerName)`，保留 Before/After 日志。
- CAReadLayerNameById、CAReadLinetypeNameById：两处 `crx_free(pName)` 改为 `crxutDelString(pName)`。
- 未修改任何其他命令、工程运行库或工具集。

#### 实机测试边界
- 上一版 `crx_free` 候选已在用户机器上确认崩溃于调用内部（日志止于 Before）。
- 本版必须先 Release|x64 编译，再仅测试一次 CALAYERS。若仍在 Before/After 之间闪退，停止并回收日志；不能继续轮换释放器。
- CAReadLayerNameById/CAReadLinetypeNameById 的变更仍需后续实体命令验证。


### 2026-12-01｜crxutDelString 候选版 Release x64 编译通过

- 用户提供 VS 截图确认：Release|x64，全部重新生成 1 成功、0 失败、0 跳过，耗时 13.736 秒。
- 本轮产物为 `crx-native-plugin/build/x64/Release/CAXAHelper.crx`。
- 编译通过仅证明编译/链接成功，不代表释放行为实机正确。
- 下一步：完全退出 CAXA 2024，重新启动，在空白测试图加载上述新 CRX，只执行一次 CALAYERS。检查是否成功读取13个图层，以及日志是否出现 `Before crxutDelString(layer name)` 和 `After crxutDelString(layer name)`。如闪退立即停止，不重复执行，保留最新日志。


### 2026-12-01｜CALAYERS 释放边界第三次失败；下一轮隔离 CString 堆活动

#### 最新用户日志
- `getName` 返回 status 0，名称已复制后，日志停在 `Before crxutDelString(layer name)`；没有 After，CAXA 再次直接闪退。
- 已确认：原版 `free()`、`crx_free()`、`crxutDelString()` 三种释放调用在当前 CALAYERS 流程中均未通过；跳过释放版本通过。不能再把某个释放 API 宣称为已确定的正确释放器。

#### 本轮单变量诊断改动
- 不再在释放前构造/分配 CString：先将名称复制到固定栈缓冲区 `CxCHAR[1024]`，再执行官方示例所用的 `free(pLayerName)`，释放后才从栈缓冲区构造 CString。
- 目的：隔离“CString 堆分配/赋值与 SDK 名称缓冲区释放之间的交互”是否导致堆损坏。此前释放操作发生在 `layerName = pLayerName` 之后，可能使 CString 的堆活动与释放错误纠缠；本轮只改变先后/中间复制载体，不把 free 认定为正确。
- 这仍是诊断版本。若 Before/After 均出现，再观察后续图层读取；若仍在 Before 后闪退，则进一步说明问题不只是 CString 赋值顺序，停止继续更换释放器。
- 当前 CALAYERS 使用 `free()`，仅因这是官方 OperateLayer 示例实际采用的方式，用于控制变量；若不通过，不能保留为最终方案。

#### 用户下一步
1. 拉取最新 `feature/crx-native-plugin` 提交并 Release|x64 重新生成。
2. 在空白测试图只运行一次 CALAYERS。
3. 查看日志是否出现 `After free(layer name; stack-copy diagnostic)`；闪退则立即停止并发送日志。


### 2026-12-01｜栈缓冲区隔离诊断仍在 free() 处闪退

- 用户最新实测：Release|x64 诊断版编译成功；CALAYERS 日志到达 `Layer name copied to stack buffer`、`Before free(layer name; stack-copy diagnostic)` 后直接闪退，没有 After。
- 本次先复制到固定栈缓冲区，再释放返回指针；仍然在释放调用附近失败，因此 CString 动态分配/赋值不是唯一触发条件，不能继续沿“先构造 CString 导致 free 崩溃”方向推断。
- 历史对照：跳过释放版本可读取13个图层且不闪退；free、crx_free、crxutDelString 均在释放调用附近闪退。读取阶段（getLayerTable/newIterator/getRecord/getName/复制名称）能正常完成。
- 官方 OperateLayer 示例确实使用 `getName(CxCHAR*&)` → 赋值给 CString → `free(name)`，其工程 Release 使用 v142、/MD；但当前插件采用相近调用仍崩溃。头文件仅声明接口，未明确所有权，不能单凭示例或函数名断定根因。
- 下一步停止用户侧重复测试。重新审查当前插件与官方 OperateLayer 示例的完整调用上下文、CRX 入口/模块初始化、目标数据库/对象关闭时序、导入库与实际加载 DLL 版本；在找到明确差异前不再轮换释放函数，也不把泄漏作为最终修复。
- 当前结论：CALAYERS 的图层读取功能已实测可用（13条/0读取失败，限于跳过释放诊断版）；正常释放路径仍未解决，命令尚未达到可交付状态。


### 2026-12-01｜对照 SDK 官方 OperateLayer 样例后的结论与下一项对照实验

#### 已直接检查 CRX(2).zip 中的官方样例
- 文件：`ObjectCRX_Samples/Chapter04_SymbolTable/OperateLayer/CrxEntryPoint.cpp`。
- `CRXExportLayer()` 的图层路径为：`getLayerTable(kForRead)` → `newIterator` → `getRecord(kForRead)` → `getName(layerName)` → `CString = layerName` → `free(layerName)` → 读取 color → `pLayerTblRcd->close()` → iterator 递增 → 最后 delete iterator、close table。
- 当前 CALAYERS 的核心 API 调用、图层记录关闭及迭代器/表关闭顺序与此样例基本一致。栈缓冲区版仍在 free 调用附近闪退。
- 官方样例项目 Release|x64 明确使用 v142、MFC Dynamic、`MultiThreadedDLL (/MD)`；当前 CAXAHelper Release|x64 同样使用 v142、MFC Dynamic、`/MD`。因此“工具集或 CRT 配置明显不一致”目前没有证据支持。
- 官方样例的模块初始化也是 `AC_IMPLEMENT_EXTENSION_MODULE` + DllMain AttachInstance/DetachInstance，与当前 CAXAHelper.cpp 结构基本一致。样例宏 `OPERATELAYER_MODULE` 与当前 `CAXAHELPER_MODULE` 名称不同，但 SDK 头文件搜索未发现它们参与 CRXDB/CRXEDAPI 内存宏定义；不能据此认定原因。
- SDK 头文件只声明 `getName(CxCHAR*&)`，未写明输出缓冲区的分配/释放契约；样例使用 `free()` 只是代码示例，不能证明该路径在当前 CAXA 2024 安装中运行成功。

#### 当前最合理的下一步（先做对照，不改主插件）
- 直接构建 SDK 自带的独立 `OperateLayer.vcxproj`，在同一台 CAXA 2024 中加载其 `.crx`，运行官方命令 `GExportLayer`。
- 若官方样例也在 `free(layerName)` 处闪退：问题落在 SDK 样例/API/当前安装环境这一层，不能再改主插件释放函数。
- 若官方样例成功：说明同一主机、同一 SDK 下官方释放路径可用，下一步对照两个模块的实际加载 DLL 路径、模块状态和命令调用上下文，定位当前插件特有差异。
- 官方样例会写入 `C:\\layers.txt`。测试前确认该文件可写；只运行一次。该测试不修改主插件源码。

#### 用户操作入口
`E:\\caxacad\\2024\\CRX\\ObjectCRX_Samples\\Chapter04_SymbolTable\\OperateLayer\\OperateLayer.vcxproj`

先尝试在 VS 打开该项目，选择 Release|x64 并生成；如果出现找不到 SDK include/lib 路径，不要修改项目，先截图反馈。生成成功后再加载其输出的 OperateLayer.crx 并运行 GExportLayer。


### 2026-12-01｜官方 OperateLayer 首次运行未进入图层读取：导出文件创建失败

- 用户在 CAXA 中执行官方命令后，命令行短暂提示“创建……失败”，但 CAXA 未闪退。
- 直接核对 SDK 原始 `OperateLayer/CrxEntryPoint.cpp`：`CRXExportLayer()` 首先执行 `CStdioFile::Open(C:\\layers.txt, modeCreate | modeWrite)`；若打开失败，立即输出“创建导出文件失败！”并 return。只有文件创建成功后，才会调用 getLayerTable、getName、free 等图层读取/释放代码。
- 因此用户这次观察到的现象与官方源码中的文件创建失败分支高度吻合；本次运行没有验证到 getName/free，也不能据“不闪退”推断释放问题已解决。
- 最可能原因是当前进程无权在 C:\ 根目录创建 layers.txt，或该文件/路径被占用；当前尚未直接确认具体 Windows 错误码。
- 下一步：只修改本地 SDK 示例的输出路径，将 `_T("C:\\layers.txt")` 改为仓库目录下可写路径 `_T("E:\\CAXA助手\\caxa-library-helper\\layers.txt")`，重新生成 OperateLayer 项目（不必重建36个示例）；加载新生成的 OperateLayer.crx，再运行 GExportLayer。若成功生成 layers.txt，才说明官方样例走过 getName/free 路径，可用于与当前插件对照。
- 导入命令中的 `C:\\layers.txt` 也存在同样路径约定，但本轮只测试导出命令；不要运行 GImportLayer。


### 2026-12-01｜官方 OperateLayer 实机运行：文件创建成功后 CAXA 闪退

- 用户报告：执行官方 `GExportLayer` 后，鼠标转圈，随后 CAXA 闪退；未见明确错误弹窗。
- 用户提供的 layers.txt 截图显示文件已存在但内容为空。
- 依据官方源码：文件在循环开始前打开；每条记录只有在完成 getRecord、getName/free、读取颜色、打开线型记录、getName/free、读取线宽后才调用 WriteString。因此“空文件”只能证明文件创建成功，不能证明进入/完成任一图层记录处理；崩溃位置仍未确定。
- 由于官方样例本身也闪退，不能再把问题限定为当前 CAXAHelper 插件的 CString/释放实现。可能位置包括图层表/迭代器、图层名称释放、线型对象打开/名称释放、写入等，必须增加逐阶段持久化日志定位。
- 下一步：给官方 OperateLayer 的 CRXExportLayer 添加写入到 E:\\CAXA助手\\caxa-library-helper\\OperateLayer_trace.log 的 Win32 文件日志，并在每个 API 调用前后 FlushFileBuffers；只运行一次 GExportLayer。依据最后日志标记确定准确位置，再决定后续处理。不要再直接运行未加日志的官方样例，也不要重试当前 CALAYERS。


### 2026-12-01｜已生成官方 OperateLayer 逐阶段诊断源码

- 根据用户已上传的 SDK 原始 `OperateLayer/CrxEntryPoint.cpp`，生成独立诊断替换文件：`OperateLayer_CrxEntryPoint_diagnostic.cpp`（本次对话附件）。不将 CAXA SDK 官方源码副本提交进 GitHub，避免第三方 SDK 源码再分发。
- 诊断版本保留官方导出流程及关键调用顺序，并在文件打开、workingDatabase、getLayerTable、newIterator、getRecord、图层 getName/CString/free、color、线型对象打开、线型 getName、线型记录 close、CString/free、lineWeight、WriteString、record close、iterator delete、table close 前后写入并 FlushFileBuffers。
- 特别保留官方样例“线型 getName 后先 close 线型记录，再将 linetypeName 赋值给 CString”的原始顺序，以便日志判断 close 是否使返回指针失效；本轮不擅自修复该可疑顺序。
- 导出文件路径固定为用户此前选定的 `E:\\CAXA助手\\caxa-library-helper\\layers.txt`；追踪日志为同目录 `OperateLayer_trace.log`。
- 用户需用附件替换本机 SDK 中 `CRX\\ObjectCRX_Samples\\Chapter04_SymbolTable\\OperateLayer\\CrxEntryPoint.cpp`，只重新生成 OperateLayer 项目，加载新生成的 `E:\\caxacad\\2024\\x64\\Release\\Intermediate\\OperateLayer\\OperateLayer.crx`，只运行一次 GExportLayer，再发送 `OperateLayer_trace.log`。
- 本诊断文件尚未由用户本机编译；在用户反馈编译成功前，不宣称已编译验证。


### 2026-12-01｜官方 OperateLayer 诊断版编译成功

- 用户发现替换文件被 Windows 保存为 `CrxEntryPoint.cpp.cpp`，已在资源管理器中改回 `CrxEntryPoint.cpp`；此前 C1083/E1696 的直接原因是文件名/扩展名错误，不是工程目录或 SDK include 路径。
- 官方 `OperateLayer` 项目重新生成成功：Release|x64，1 成功、0 失败、0 跳过，耗时约 4.474 秒。
- 输出路径由 VS 构建日志确认：`E:\\caxacad\\2024\\x64\\Release\\Intermediate\\OperateLayer\\OperateLayer.crx`。
- 当前生成物是加入 Win32 持久化阶段日志的官方样例诊断版；尚未在 CAXA 实机执行。
- 下一步：完全退出 CAXA，重新启动；加载上述新生成的官方 OperateLayer.crx（不要加载旧版本），只执行一次 `GExportLayer`。随后读取 `E:\\CAXA助手\\caxa-library-helper\\OperateLayer_trace.log` 完整内容。若 CAXA 闪退，仍读取同一日志；不要重复运行。不要运行 GImportLayer，也不要运行当前主插件 CALAYERS。
- 诊断输出文件为 `E:\\CAXA助手\\caxa-library-helper\\layers.txt`。


### 2026-12-01｜官方 OperateLayer GExportLayer 实机诊断：释放图层名时闪退

- 用户在 CAXA 2024 加载重新生成的官方 SDK `OperateLayer.crx`，执行一次 `GExportLayer` 后，进程仍闪退。
- 最新日志顺序：
  ```
  Before export file Open
  After export file Open
  Before workingDatabase
  After workingDatabase: non-null
  Before getLayerTable
  After getLayerTable status: 0
  Before newIterator
  After newIterator status: 0
  Layer 1: before getRecord
  After getRecord status: 0
  Before layer getName
  After layer getName status: 0
  Before CString assignment from layerName
  After CString assignment from layerName
  Before free(layerName)
  ```
- 已确认：文件打开、工作数据库获取、图层表获取、迭代器创建、第一条记录读取、getName 调用及 CString 复制均已完成；最后日志停在释放前。当前故障范围高度集中在 `free(layerName)` 释放调用或此前已造成、恰在释放时暴露的堆损坏。
- 尚不能仅凭日志断言标准 `free()` 本身就是根因；仍需隔离验证 SDK 分配器/CRT 堆是否匹配，以及释放前内存是否已损坏。
- 下一步采用单次隔离实验：在官方 OperateLayer 诊断源码中，仅暂时跳过 `free(layerName)`（保留 CString 复制；将日志改为 `Free skipped intentionally for allocator isolation`），其他代码完全不变，重新生成 Release|x64，重启 CAXA，加载新生成的 OperateLayer.crx，仅运行一次 GExportLayer。此轮允许该单次测试暂时泄漏一个图层名称缓冲区；进程退出后由操作系统回收。不要循环运行。
- 结果判断：若跳过释放后能越过图层名称阶段并完成导出，则强烈支持释放函数/分配器不匹配问题；若仍闪退，使用新日志定位下一条调用，说明问题不只在 free。
- 本轮未改主插件源码、未改 SDK 配置、未提交未经验证的释放函数替换。当前 CALAYERS 主插件仍不得运行。


### 2026-12-01｜官方 OperateLayer 第二轮隔离测试：线型名称释放阶段仍闪退

- 用户按上一轮要求仅注释图层名称的 `free(layerName)`，保留名称复制，并运行一次 `GExportLayer`。
- 新日志确认程序已越过图层名称释放点和颜色读取，且成功打开线型记录、调用线型 `getName()`、关闭线型记录、将名称复制到 CString。
- 最新日志末尾：
  ```
  Before linetype getName
  After linetype getName status: 0
  Before linetype record close (name pointer still held)
  After linetype record close (name pointer still held)
  Before CString assignment from linetypeName
  After CString assignment from linetypeName
  Before free(linetypeName)
  ```
- 当前闪退位置收敛至线型名称释放阶段，但尚不能断言仅是释放器不匹配。日志揭示一个额外高风险顺序：线型记录在名称指针仍被持有时先执行 `close()`，随后才复制 `linetypeName`。若名称指针由记录对象拥有，close 后指针可能失效；后续 CString 复制/释放可能造成 use-after-free 或 double-free。
- 下一步不再盲目注释更多 free，也不运行主插件。请用户在官方 SDK `OperateLayer` 的 `CrxEntryPoint.cpp` 中搜索 `Before linetype record close`，提供该段前后约 25 行代码截图/文本，确认准确的 API 调用顺序与释放语句；随后将诊断代码调整为先把名称复制到 CString/自有缓冲区，再 close 记录，并按 SDK 明确的内存所有权约定处理返回指针。若 SDK 文档/头文件没有说明 getName() 返回内存的所有权，不得猜测使用 free/crx_free/crxutDelString。
- 本轮实测：跳过 layerName free 后仍闪退，但成功越过该点；linetypeName free 前闪退。没有对 linetypeName free 做任何改动。
- 当前官方诊断项目可编译；CAXA 实机仍未通过。主插件 CALAYERS 不运行、不改动。
