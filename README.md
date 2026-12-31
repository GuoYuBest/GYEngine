# GYEngine

GYEngine 是运行在 Windows 上的 C++ 3D 引擎和场景编辑器。启动编辑器后会进入内置演示场景，可以浏览和编辑场景对象，观察材质、灯光和阴影，并查看骨骼角色的循环动画。

## 编辑器截图

### 材质编辑器

在同一窗口调整底色、粗糙度、金属度和贴图，并在左侧实时预览 PBR 材质球。

![GYEngine 材质编辑器，左侧为实时材质球，右侧为材质参数](docs/screenshots/material-editor.png)

### 骨骼网格与动画预览

在资源预览里查看蒙皮网格与骨骼层级，也可以播放动画或拖动时间轴。

![GYEngine 骨骼网格预览，显示模型、骨骼层级和动画控制](docs/screenshots/skeletal-mesh-preview.png)

### 室外阴影测试场景

在固定方向光下观察近、中、远三个投影。可从编辑器的 **Scenes → Outdoor Shadow Test** 打开同一场景。

![GYEngine 室外测试场景中三个不同距离的方块及其投影](docs/screenshots/outdoor-shadow-test.png)

## 基本情况

| 项目 | 当前情况 |
| --- | --- |
| 平台和语言 | Windows x64，C++17，Win32 窗口与输入 |
| 渲染 | Direct3D 12 和 HLSL，场景颜色以线性 FP16 渲染，经过色调映射与边缘抗锯齿后输出 |
| 编辑器 | Dear ImGui 停靠布局，提供视口、大纲、详情、资源浏览、日志和蓝图编辑器 |
| 构建 | Visual Studio / MSBuild，当前验证配置为 `Debug \| x64` |
| 默认场景 | 静态几何体、材质演示、天空和雾，以及循环播放挥手动画的 `Waving Robot` |
| 工程入口 | [GYEngine.sln](GYEngine.sln)，构建产物为 `Binaries/Win64/GYEngine.exe` |

## 构建与运行

启动时编译的着色器字节码会缓存在 `Saved/ShaderBytecode/`。着色器源文件、宏、入口或编译选项变化时会生成新的缓存项。

1. 安装 Visual Studio 或 Visual Studio Build Tools，启用「使用 C++ 的桌面开发」，并安装 MSVC x64 工具集和 Windows 10 或 11 SDK。`Debug | x64` 使用当前环境的默认 MSVC 工具集，Visual Studio 2022 对应 v143。
2. 首次检出时使用 Git LFS 下载工程所需的 FBX SDK 库。在仓库根目录执行 `git lfs pull`。
3. 在 Visual Studio 打开 [GYEngine.sln](GYEngine.sln)，选择 **Debug** 和 **x64**，生成解决方案。也可以在 Developer PowerShell 中运行以下命令。

   ```powershell
   msbuild .\GYEngine.sln -m -p:Configuration=Debug -p:Platform=x64
   ```

4. 构建成功后，在 Visual Studio 启动 `GYEngine` 项目，或从仓库根目录运行以下命令。

   ```powershell
   .\Binaries\Win64\GYEngine.exe
   ```

构建会先编译 `GYBuildTool`，再把反射声明和注册代码生成到 `Intermediate/x64/Debug/CodeReflection/`。FBX 运行库由构建复制到输出目录。运行时从可执行文件所在目录向上查找 `Content/` 和 `Shaders/`。日志和编辑器布局分别写入 `Saved/Logs/` 和 `Saved/imgui.ini`。

Debug x64 默认允许每个原生项目并行编译 8 个源文件。`-p:GYCompileJobs=4` 可调低并行数。GYEngine 主工程使用由稳定 SDK 和标准库头组成的预编译头，排查包含依赖时可用 `-p:GYUseEnginePch=false` 构建。

## 创建和打开游戏项目

在编辑器菜单中选择 **Project → New Project…**，选择父目录并输入项目名称。编辑器会新建项目目录并打开一张带地面、方向光和天空球的 `Main` 关卡。可以用 **Project → Open Project…** 打开 `.gyproject`，也可以从项目目录用 **Open in GYEngine** 快捷方式启动关联的编辑器。

| 项目文件或目录 | 用途 |
| --- | --- |
| `<项目名>.gyproject` | 记录项目版本、启动关卡和创建时关联的 GYEngine 编辑器。 |
| `<项目名>.sln` | Rider 和 Visual Studio 的入口，包含游戏工程及引擎工程的引用。 |
| `<项目名>.vcxproj` 和 `.vcxproj.filters` | 定义 IDE 构建、启动配置以及脚本和资源的分组。 |
| `Content/Levels/Main.gylevel` | 新项目的初始 3D 关卡，可在编辑器内替换。 |
| `Content/` | 存放本项目的关卡、模型、材质和纹理。 |
| `Saved/` | 存放本项目的日志、编辑器布局和游戏包。 |

在 **Project → Choose Startup Level…** 中选择项目 `Content/` 下已保存的 `.gylevel`。编辑器会把选择写入 `.gyproject`，下次正常打开项目时加载该 Level。也可以用 **Project → Set Current Level as Startup** 将当前已保存的 Level 设为默认关卡。**Project → Package Game…** 同样使用这个关卡作为游戏入口。项目以单独的编辑器进程打开，可以同时编辑多个项目。命令行也可创建和打开项目。

```powershell
.\Binaries\Win64\GYEngine.exe --create-project E:\GYProjects\FirstGame\FirstGame.gyproject
.\Binaries\Win64\GYEngine.exe --project E:\GYProjects\FirstGame\FirstGame.gyproject
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\Tools\PackageGame.ps1 -Project E:\GYProjects\FirstGame\FirstGame.gyproject
```

打开游戏目录里的 `.sln` 时，游戏工程、**Engine** 和 **Programs** 位于解决方案顶层。把游戏工程设为启动项目，并启用 IDE 的运行前构建。关联源码版时，游戏工程先增量构建 GYEngine，再编译项目的 TypeScript，启动时使用当前配置（`Debug | x64` 或 `Release | x64`）输出的编辑器打开游戏项目。

已有项目可用 **Project → Generate IDE Solution** 更新构建和启动配置，或刷新脚本及资源分组。使用仅含发布文件的编辑器时，游戏工程只编译项目脚本，并启动项目关联的可执行文件。

```powershell
.\Binaries\Win64\GYEngine.exe --generate-project-solution E:\GYProjects\FirstGame\FirstGame.gyproject
```

### 选择渲染管线

打开游戏项目后，在 **Project → Render Pipeline** 选择 **Forward** 或 **Deferred**。设置保存在 `.gyproject`，重新打开项目后生效。**Play** 使用当前编辑器实际运行的管线，**Package Game…** 使用项目已保存的管线。

**Forward** 是新项目和旧项目的默认值。**Deferred** 将普通不透明 PBR 写入 G-buffer，再集中计算光照。透明材质和其他着色模型继续走前向通道，两种模式共用现有场景颜色合成，主光照最多处理 16 盏灯。线框预览使用前向通道。后台基线的 `summary.txt` 会记录实际绘制的管线和延迟几何绘制次数。

## 打包 Windows 游戏关卡

使用引擎内置工作区时，先将关卡保存到 `Content/`，再在源码版编辑器的 **Scenes → Package Game...** 中选择该关卡。也可以在开发机上运行以下命令。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\Tools\PackageGame.ps1 -Level .\Content\Levels\Gallery.gylevel
```

打包使用 `Release | x64`。游戏构建的二进制和导入库位于 `Binaries/Win64/Game/`，对象文件和反射代码位于 `Intermediate/x64/ReleaseGame/`。用于导出资源依赖的编辑器构建位于 `Binaries/Win64/Cook/`，中间文件位于 `Intermediate/x64/ReleaseCook/`。发布 ZIP 输出到 `Saved/Packages/`。

包内的 `GameStartup.txt` 指定启动关卡。完整解压后双击 `GYGame.exe`，即可使用关卡保存的相机和光照设置运行。游戏目标将编辑器源码和 ImGui 排除在编译之外。运行需要支持 Direct3D 12 的 Windows x64 设备。

游戏包按关卡收集网格、材质、贴图与烘焙光照等资源，着色器根据 [运行时入口](Tools/GameShaderRoots.txt) 收集包含文件。已保存的引用资源可以直接随包发布，自定义光照烘焙文件会保留原有的项目相对路径。对于代码或脚本在运行中动态加载的资源，使用 `-AssetManifest` 传入 UTF-8 文本，每行填写一个 `Content/` 相对路径，允许空行和 `#` 注释。清单列出的额外 `.gylevel` 也会递归收集关卡依赖，启动关卡仍由 `-Level` 指定。

游戏项目还可在 `.gyproject` 同级放置可选的 `GameAssets.txt`。项目菜单和命令行打包都会读取它，格式与 `-AssetManifest` 相同。例如，`Content/Levels/Second.gylevel` 和 `Content/Audio/Jump.wav` 可作为两行加入清单供脚本加载。

## 用 TypeScript 编写游戏逻辑

新项目包含 `tsconfig.json` 和 `Scripts/`。已有项目可用 **Project → Enable TypeScript…** 添加配置，也可用 **Project → Compile TypeScript** 单独检查和编译脚本。开发机需要 Node.js 和 npm，编译器使用固定版本的 TypeScript 5.9.3。

- `Scripts/main.ts` 用 `GYEngine.registerGame` 注册 `beginPlay()` 和 `tick(deltaSeconds)`，两个回调可按需定义。
- `Scripts/engine.d.ts` 提供编辑器类型提示。使用 `GYEngine.setActorRotation(name, pitch, yaw, roll)` 按关卡对象名设置角度，单位是度。
- **Play** 和 **Package Game…** 会先运行类型检查和编译，各自使用本次生成的脚本。手动编译结果写入 `Saved/ScriptBuild/Game.js`，独立游戏包带上 `Scripts/Game.js`。Windows 游戏使用系统的 JavaScript 运行时，玩家无需安装 Node.js 或 TypeScript。

项目的第一版脚本按 ES5 目标编译成单一脚本。逻辑可以拆成多个 `.ts` 文件，通过同一份 `tsconfig.json` 编译。编译失败时编辑器显示 TypeScript 文件和行号，Play 与打包会保留在失败前的状态。

### 在 TypeScript 中控制玩家

[GameplayFramework](Source/GYEngine/Engine/GameplayFramework/) 中的 `PlayerController.h/.cpp` 负责每个游戏世界的本地玩家控制。放置 Pawn 和 Camera 后，可在 Details 中通过 **Control on Start** 和 **Use on Start** 指定自动控制的 Pawn 和启动相机。默认 WASD 相对于 Pawn 自身的朝向移动。Play 中切换 Pawn 或相机只影响本次运行。

| TypeScript API | 用途 |
| --- | --- |
| `possessPawn(name)`、`unpossessPawn()`、`getControlledPawnName()` | 接管、解除控制和查询当前 Pawn。没有控制对象时查询返回 `null`。 |
| `movePlayer(forward, right, deltaSeconds)` | 沿当前 Pawn 的前向和右向移动。输入轴范围为 `[-1, 1]`，时间单位为秒。 |
| `setPlayerRotation(pitch, yaw, roll)` | 设置当前 Pawn 的绝对旋转，单位为度。 |
| `getPlayerMoveInput()`、`setDefaultPlayerMovementEnabled(enabled)` | 读取 WASD 的 `{ forward, right }` 输入，可关闭引擎的默认移动，由脚本处理同一份输入。 |
| `setPlayerCamera(name)` | 将游戏视角切换到指定的 Camera Actor。 |

按名字接管 Pawn 或切换相机时，目标名称在当前关卡中需唯一。找不到目标、存在重名或类型不符时返回 `false`，当前控制关系和视角保持原状。新项目会生成完整的 `Scripts/engine.d.ts`。已有项目可从 [类型声明模板](Tools/TypeScript/engine.d.ts) 同步新增的方法声明。

```typescript
GYEngine.registerGame({
    beginPlay() {
        if (!GYEngine.possessPawn("Player Pawn")) {
            throw new Error("请在关卡中放置名为 Player Pawn 的 Pawn");
        }
        GYEngine.setPlayerRotation(0, 90, 0);
        GYEngine.setPlayerCamera("Game Camera");
        GYEngine.setDefaultPlayerMovementEnabled(false);
    },
    tick(deltaSeconds) {
        const { forward, right } = GYEngine.getPlayerMoveInput();
        GYEngine.movePlayer(forward, right, deltaSeconds);
    }
});
```

### 配置游戏输入

在 `.gyproject` 同级创建可选的 `InputActions.txt`，用 UTF-8 文本逐行配置 `动作=按键`。下面的配置把跳跃改成 J 并添加地图动作。

```text
# 把跳跃改成 J，并增加一个游戏自定义动作。
Jump=J
Restart=R
Interact=E
ShowMap=M
```

默认绑定为 `Jump=Space`、`Restart=R`、`Interact=E` 和 `MoveForward=W`、`MoveBackward=S`、`MoveLeft=A`、`MoveRight=D`。文件中的条目覆盖对应默认绑定，`None` 解除绑定。动作名区分大小写。按键名可用字母、数字、F1–F12、Space、Enter、Tab、Escape、Backspace、Delete、Home、End、PageUp、PageDown、方向键、Shift 和 Ctrl。修改后重新进入 Play，Windows 打包会携带项目配置。跑酷和普通 Pawn 读取同一套输入动作。

菜单默认用 **Tab** 切换选项（`MenuNext`），用 **Enter** 确认（`MenuAccept`）。**Esc** 默认映射到 `Pause`，游戏脚本可用该动作打开自己的暂停菜单。

在 `tick` 中通过 `GYEngine.getInputAction("Interact")` 读取 `down`、`pressed` 和 `released`。按住只持续报告 `down`，两个游戏更新之间完成的短按可以同时报告 `pressed` 和 `released`。

### 游戏 HUD、触发事件与重开

- `setHudText(id, text, anchor, x, y, fontPixels)` 显示文字，`setHudProgress(id, value, anchor, x, y, width, height)` 显示从 0 到 1 的进度。再次使用相同 ID 会更新元素。用 `removeHudElement(id)` 删除一个元素，或用 `clearHud()` 清空。锚点可选 `topLeft`、`topRight`、`bottomLeft`、`bottomRight`、`center`，偏移单位为像素，向右和向下为正。
- 在 `GYEngine.registerGame` 中定义事件回调 `onTriggerEnter(name)` 和 `onTriggerExit(name)`，接收本地 Pawn 的触发区进入和离开。回调在该帧的 `tick` 之前执行，也可以用 `hasEnteredTrigger(name)`、`hasExitedTrigger(name)` 和 `isOverlappingTrigger(name)` 查询。
- `restartLevel()` 请求在安全的帧边界重开当前游戏关卡。重开会重新创建游戏世界与脚本，清空游戏 HUD 并再次执行 `beginPlay`。编辑器从本次 Play 启动时的关卡快照重开，包括当时尚未保存的修改。独立包从本次启动时加载的关卡重开。

```typescript
GYEngine.registerGame({
    beginPlay() {
        GYEngine.setHudText("status", "Reach the finish", "topLeft", 24, 20, 24);
        GYEngine.setHudProgress("progress", 0, "topLeft", 24, 60, 180, 10);
    },
    onTriggerEnter(name) {
        if (name === "Trigger Volume") {
            GYEngine.setRunnerPaused(true);
            GYEngine.setHudText("status", "Finished", "topLeft", 24, 20, 24);
            GYEngine.setHudProgress("progress", 1, "topLeft", 24, 60, 180, 10);
        }
    },
    tick() {
        if (GYEngine.getInputAction("Restart").pressed) {
            GYEngine.restartLevel();
        }
    }
});
```

### 搭建跑酷赛道

1. 在 **Windows → Place Actors** 中放置数个 Cube。选中平台，在 **DetailsEditor → Box Collision** 中点击 **Add Blocking Collision**，调整 **Half Extents** 和 **Center Offset**。相邻平台之间留出缺口。
2. 放置 Pawn，将它摆在第一个平台上，朝向赛道，启用 **Control on Start**。在 **Runner Movement** 点击 **Add Movement Component** 并把 **Movement Mode** 设为 **Auto-run**，再调整 **Run Speed**、**Jump Speed** 和 **Gravity**。让玩家的碰撞盒底面位于起跑平台上表面。
3. 在赛道末端放置 **Trigger Volume** 并设置范围。记下它在 **OutLine** 中的实际名称，供脚本查找。用普通网格摆放游戏内可见的终点标记。放置 Camera 并启用 **Use on Start**，使赛道处于画面内。
4. 保存关卡，进入 **Play**。跑酷 Pawn 自动前进，按 **Jump** 动作键跳跃，默认是空格。关卡也可作为项目启动关卡打包。

编辑视口以线框显示触发区和选中的碰撞体。可以从 **OutLine** 选中触发区。盒子的尺寸和偏移随 Actor 缩放，碰撞盒保持世界坐标轴对齐。

项目脚本可以用 `getPlayerPosition()` 判断掉落，用 `hasEnteredTrigger("Trigger Volume")` 查询第一个触发区的进入事件，再用 `setRunnerPaused(true)` 暂停角色。调用 `resetRunner()` 可把受控跑酷 Pawn 恢复到接管时的起始位置和朝向并恢复跑动。脚本还可以调用 `isOverlappingTrigger(name)` 查询当前重叠、`isRunnerGrounded()` 查询落地，以及 `jumpRunner()` 请求跳跃。通关、失败后的操作和显示由游戏项目定义。

### 两关跑酷示例

[Samples/TwoLevelRunner](Samples/TwoLevelRunner/) 是一份可编辑、可打包的完整示例。第一关 **Auto Run** 使用自动跑和固定相机，第二关 **Free Run** 使用 WASD 移动和跟随相机。每关限时 30 秒。按空格跳跃，掉落或超时后按 R 重开。Esc 暂停，菜单使用 Tab 和 Enter。第一关通关后选择 **Continue to Free Run**。进度写入游戏的 `Saved/GameSaves`，下次打开游戏仍可从第一关的暂停菜单选择 **Free Run**。

黄色线标出各缺口的建议起跳位置。第二关先沿白色箭头靠右，再在黄色线附近按空格。小视口中，路线提示显示在左下角，按键说明和计时显示在左上角。

| 文件或目录 | 用途 |
| --- | --- |
| `Content/Levels/AutoRun.gylevel`、`FreeRun.gylevel` | 两条赛道、玩家、相机和终点触发区。 |
| `Content/Prefabs/Platform.gyprefab` | 两关共用的平台预制体。可通过 **Edit → Place Prefab…** 继续搭建赛道。 |
| `Content/Audio/Clear.wav` | 通关时播放的原创 PCM 音效。 |
| `Scripts/main.ts` | 计时、失败、暂停菜单、重开、切关和解锁逻辑。 |
| `Prepare.ps1`、`GameAssets.txt`、`tsconfig.json` | 生成本机项目入口和类型声明，登记运行时资源并配置脚本编译。 |

在仓库根目录完成 Debug x64 构建后，运行下面两行打开示例，再在编辑器中点击 **Play**。

```powershell
$sample = .\Samples\TwoLevelRunner\Prepare.ps1
.\Binaries\Win64\GYEngine.exe --project $sample
```

用 **Project → Package Game…** 打包，或在仓库根目录运行以下命令。解压后运行 `GYGame.exe`。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\Tools\PackageGame.ps1 -Project $sample
```

### 角色控制和跟随相机

选中 Pawn，从 **DetailsEditor** 添加移动组件，选择 **Character** 可用方向动作移动并启用重力、跳跃和盒形阻挡。**Auto-run** 沿 Pawn 朝向自动前进。选中 Camera，启用 **Use on Start** 和 **Camera Follow → Follow Controlled Pawn**。用 **World Offset** 调整相机相对角色的世界坐标偏移，用 **Smoothing** 调整跟随速度，设为 0 可立即跟随。相机会朝向当前受控角色。

Character 模式下，`movePlayer()` 提交下一次物理更新的移动轴，适用于由游戏脚本控制移动的场景。

### 从脚本操作 Actor 和游戏关卡

- `findActorId(name)` 把当前关卡内的唯一名称解析为十进制字符串 ID。可把 ID 用在脚本中并保存在游戏数据里。重命名、保存和重开会保留关卡对象的 ID，复制和预制体实例化会分配新 ID。旧关卡首次加载时分配 ID，保存后写入 V4。
- `getActorTransform(id)` 读取位置、旋转、缩放和可见性。`setActorPosition`、`setActorRotationById`、`setActorScale` 按 ID 更新变换，`setActorVisible(id, visible)` 控制网格显示。碰撞和触发行为继续生效。`spawnActor(name)` 和 `destroyActor(id)` 管理只存在于当前游戏世界的空 Actor，可用于动态位置标记和脚本引用。
- `loadLevel("Levels/Second.gylevel")` 在帧边界加载 Content 下的关卡，重建脚本与 HUD 并执行 `beginPlay`。通过 `getCurrentLevel()` 区分各关。把脚本切换到的额外关卡列在 `GameAssets.txt`。
- `setHudButton` 使用与 `setHudText` 相同的参数。用 Tab 切换焦点、Enter 确认，脚本从 `wasHudButtonPressed(id)` 读取本帧选择。`setGamePaused(true)` 冻结游戏对象，脚本仍能在 `tick(0)` 中处理菜单。`isGamePaused()` 可读取当前状态。
- `playSound("Audio/Jump.wav")` 播放 Content 下的单声道或立体声 PCM WAV，支持 8、16 或 24 位和 8–48 kHz。用 `setSoundVolume(0.5)` 调节当前游戏会话的音量。把脚本使用的音效也列在 `GameAssets.txt`。
- `writeSave(slot, value)` 与 `readSave(slot)` 保存、读取 UTF-8 字符串，可通过 `JSON.stringify` 保存结构化状态。`writeSetting` 与 `readSetting` 用于独立的设置数据。游戏项目或解包目录的 `Saved/GameSaves` 存储存档，`Saved/GameSettings` 存储设置。名称最长 48 个字符，允许英文字母、数字、连字符和下划线。单条上限 1 MiB，缺失的条目读取为 `null`。

## 打包 Windows 编辑器

在安装了 C++ 桌面开发工作负载、Windows SDK 和 Git LFS 的 Windows 开发机上，使用 MSBuild 17.8 或更新版本执行以下命令。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\Tools\PackageEditor.ps1
```

脚本构建 `Release | x64`。编译产物位于 `Binaries/Win64/Release/`，反射代码和中间文件位于 `Intermediate/x64/Release/`，发布 ZIP 写到 `Saved/Packages/`。

包内包括 `GYEngine.exe`、运行库、关卡资源、着色器和室内光照烘焙脚本。打包资产来自 Git 已跟踪的 `Content/` 和 `Shaders/`，新建资源需要先加入 Git 才会随包发布。编辑器运行需要支持 Direct3D 12 的 Windows x64 设备。把 ZIP 完整解压到可写目录后，双击 `GYEngine.exe`。室内光照重新烘焙另需 Python，打开已烘焙关卡可以直接渲染。

## 当前功能

### 场景编辑

- 在场景视口用左键选择对象。重叠的可拾取物体按命中距离选择，选中后同步更新大纲、详情、高亮和操纵器。点击空白处可以取消选择。
- 在视口或 **OutLine** 选中关卡对象后按 `Delete`，即可从当前关卡删除。使用 **Save Level** 保存删除结果。
- 通过操纵器移动、旋转和缩放对象，在详情面板查看组件并编辑已注册的属性。
- 从 `Windows` 菜单管理 `OutLine`、`DetailsEditor`、`Browse Editor` 和 `Log` 面板。窗口支持停靠和布局保存。
- 场景视口上方中央的 **Play** 使用当前关卡内容创建试玩世界，包括尚未保存的场景修改。试玩在编辑器视口内运行。点同一位置的 **Stop** 返回原编辑世界，试玩中产生的修改随试玩世界销毁。

按住 Ctrl 在视口或 **OutLine** 切换选中对象。通过 **Edit** 菜单或快捷键编辑选区。**F2** 重命名单个对象，**Ctrl+D** 复制选区，**Ctrl+Z** 撤销，**Ctrl+Y** 重做。可撤销的关卡操作包括放置、删除、变换和 Details 属性修改。多选可一起移动、复制和删除，旋转、缩放与 Details 编辑作用于主选对象。启用 **Snap to Grid** 后用 **Grid Size** 设置放置与移动步长。

通过 **Edit → Save Selection as Prefab…** 把选区保存成项目 Content 内的 `.gyprefab`，再用 **Edit → Place Prefab…** 放置独立实例。预制体保留相对位置和组件配置。选中 Pawn 或静态网格后，在 Details 可添加或移除相应的移动或盒形碰撞配置。

通过 **Windows → Place Actors** 打开放置面板，将对象拖入中央场景视口。对象在鼠标指向的表面附近生成，自动选中，可通过视口操纵器或 **DetailsEditor** 调整。

| 对象 | 用途 |
| --- | --- |
| Actor | 空场景对象，可以在大纲中选中并调整变换。 |
| Static Mesh | 默认以立方体显示。在 Details 的 **Static Mesh** 下拉框中可选择内置几何体或已导入的 OBJ、FBX 网格，在 **Materials** 中为各个槽选择材质。 |
| Cube、Sphere、Cylinder、Cone、Plane | 引擎内置几何体。可以直接拖入场景，也可以替换已有的静态网格；关卡保存几何体类型与参数。 |
| Pawn | 可控制的立方体。在详情中启用 **Control on Start** 后，进入 Play 或启动独立游戏时可用 `W`、`A`、`S`、`D` 水平移动。 |
| Camera | 固定游戏视角。可以调整变换和垂直视野角，在详情中启用 **Use on Start** 后供 Play 和独立游戏使用。 |
| Directional Light | 方向光，适合太阳等覆盖场景的平行光照。 |
| Point Light | 点光源，适合灯泡等从一点向四周发光的物体。 |
| Spot Light | 聚光灯，适合手电筒、舞台射灯等锥形光束。 |
| Rect Light | 矩形面光源，适合窗光、灯板和柔光箱。 |

灯光在 **Place Actors → Lights** 下。点击视口中的灯光图标或大纲中的灯光，进入 **DetailsEditor → Lighting**。拖动数值可调整，按住 Ctrl 单击可直接输入。编辑会即时更新照明，保存关卡时一并保存。视口图标在 Play 时隐藏。

| 灯光属性 | 适用对象和含义 |
| --- | --- |
| Light Intensity (RGB) | 四种灯光都可调。三个非负通道共同控制光强和颜色。 |
| Range | 点光源、聚光灯、矩形面光源的最大照射距离，单位为场景单位。 |
| Falloff Start | 点光源和聚光灯的衰减起点，单位为场景单位，不能大于 Range。 |
| Inner / Outer Cone Angle | 聚光灯从中心轴量起的内外锥角，单位为度。两个角之间为光束边缘的过渡区。 |
| Width / Height | 矩形面光源的发光面宽高，单位为场景单位。 |

已有场景可以从 **Place Actors → Environment → Sky Sphere** 拖入一个天空球。天空球使用引擎自带的默认天空，可随关卡保存并在 Play 和独立游戏中显示。

关卡可以各指定一个开局 Pawn 和相机。尚未指定时，新放入的 Pawn 或 Camera 会作为开局对象，之后可在详情中切换。关卡会保存这些对象、变换和开局设置。没有指定游戏相机时，Play 和独立游戏使用关卡保存的视口相机，按住右键可以导航。

| 操作 | 按键 |
| --- | --- |
| 转动视角 | 在视口按住鼠标右键并移动鼠标 |
| 移动视口相机 | 按住右键时使用 `W`、`A`、`S`、`D`，斜向与直线等速 |
| 聚焦选中对象 | `F` |
| 切换移动、旋转或缩放操纵器 | 分别按 `W`、`E`、`R` |

### 渲染与光照

- 绘制静态网格、蒙皮网格、天空盒和透明材质。内置 PBR、Lambert、Half-Lambert 等着色模式，支持法线贴图、天空环境光、反射和折射。
- 支持平行光、点光源、聚光灯和矩形面光源，主光照最多处理 16 盏灯。平行光与聚光灯使用二维阴影图，点光源使用立方体阴影图。蒙皮模型可以投射随动画更新的阴影。
- 点光源阴影按采样纹素的光线计算接收面深度，减少灯光以掠射角照亮表面时的自阴影条纹。开启 **Point Shadow Filtering** 后，每个过滤采样也使用对应的接收面深度。
- 平行光用单张 2048² 阴影图覆盖相机前方 100 个世界单位的视锥切片。投影中心按灯光空间的纹素对齐，并在朝向光源的一侧预留深度给画面外的投影物。
- 场景在 `R16G16B16A16_FLOAT` 缓冲区内完成线性光照与混合。输出阶段执行曝光、色调映射和屏幕空间边缘抗锯齿，再绘制编辑器 UI。
- 编辑器 **Lighting** 菜单可切换屏幕空间环境光遮蔽（SSAO）。普通编辑器启动时默认关闭，**Indoor Corner Test** 默认开启。
- 有完整预烘焙资源的天空使用漫反射辐照度、GGX 镜面反射 mip 和 BRDF 查找表。引擎从 [Content/Lighting](Content/Lighting/) 读取这些线性浮点 DDS。缺少对应烘焙资源时使用普通天空贴图采样。

需要重新烘焙默认天空时，在仓库根目录用已安装 NumPy 的 Python 执行 `python Tools/BakeEnvironment.py`。工具也接受线性 RGBA16F DDS 立方图，完整参数见 [BakeEnvironment.py](Tools/BakeEnvironment.py)。编辑器启动时直接读取已烘焙的 DDS。

室内角落场景也默认启用一次静态漫反射反弹。**Lighting → Indoor Diffuse Bounce** 可独立切换。一次反弹烘焙和场景共用同一份墙体、阻挡物、底色与主光定义。调整这份定义后，运行 `python Tools/BakeIndoorCorner.py` 重新生成室内辐照度体积。[室内场景定义](Source/GYEngine/Engine/Core/IndoorCornerLayout.inl)

**Lighting → Indoor Bake** 为当前场景导出受支持的轴对齐盒体、地面和主方向光，并可设置体积范围、烘焙和应用结果。保存的 DDS 和同名配方记录场景指纹。通过 `--test-scene indoor <已保存的DDS>` 可恢复匹配的布局和烘焙结果。编辑器需要能从 PATH 启动带 NumPy 的 Python 才能直接烘焙。**Screen-Space Diffuse Bounce** 则从当前帧可见表面估算动态间接光。

**Lighting → Environment and Reflections** 可选天空、局部反射探针和屏幕空间反射。新天空用 `BakeEnvironment.py --input <cubemap.dds> --sky-key <资产键> --output Content/Lighting/Skies/<名称>` 烘焙。最多两个本地探针，输出到 `Content/Lighting/Probes/0` 或 `1`，烘焙时用 `--probe X Y Z RADIUS` 指定球形影响范围。屏幕空间反射和间接光使用当前帧屏幕内的深度、法线与颜色。

在同一菜单中，用 **Sky Light Intensity** 调整天空给物体带来的间接照明和 PBR 材质中的天空反射。倍率范围为 `0–8`，`1` 保持原强度，`0` 关闭这部分贡献。天空球背景的亮度独立于该倍率。修改会即时生效，并随关卡保存。旧关卡默认使用倍率 `1`。

**Lighting** 也可独立启用三级方向光阴影、平面软阴影、点光源多点阴影过滤和体积散射。**Scenes → Advanced Lighting Test** 提供矩形面光源、点光源、皮肤近似散射、Kajiya–Kay 头发、反射和体积光的固定测试布置。

#### 光照基线

在编辑器顶部的 **Scenes** 菜单可打开材质、室外阴影、两套室内布局和扩展光照关卡。每项在当前窗口中加载 `Content/Levels` 内对应的 `.gylevel`，资源浏览器也可以双击打开同一份资产。

在仓库根目录运行以下 PowerShell 命令。每组在独立进程中采集并自动退出，使用固定相机、灯光、1280 × 720、0 EV 和默认关闭的 SSAO。

```powershell
$baselineRun = Join-Path $PWD ("Saved/LightingBaseline/" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($preset in 'material', 'outdoor', 'indoor') {
    $presetOutput = Join-Path $baselineRun $preset
    $capture = Start-Process .\Binaries\Win64\GYEngine.exe -WindowStyle Hidden -Wait -PassThru `
        -ArgumentList "--lighting-baseline $preset `"$presetOutput`""
    if ($capture.ExitCode -ne 0 -or !(Test-Path -LiteralPath (Join-Path $presetOutput 'summary.txt'))) {
        throw "Lighting baseline failed for $preset. See Saved/Logs."
    }
}
```

- `material` 从上到下为金属与非金属，从左到右为 0.10、0.40、0.80 粗糙度，使用相同底色。
- `outdoor` 在固定方向光下观察近、中、远三处投影。
- `indoor` 用红墙、灰白地面和遮挡检验角落照明。可在输出路径后追加 `off`、`ssao`、`bounce` 或 `both`，分别采集原始对照、接触遮蔽、一次反弹和两者叠加。例如 `GYEngine.exe --lighting-baseline indoor <新输出目录> both`。省略模式沿用原始对照。
- `indoor-alt` 和 `advanced` 可分别采集第二套室内布局与扩展光照场景。光照选项可逗号连接，包含 `csm`、`soft`、`point-filter`、`volume`、`ssr`、`ssgi`、`probes`、`sky=<资产键>` 和测试用的 `no-area`。带室内烘焙 DDS 的采集可在选项之后传入保存路径。

每组输出 `scene.png`、`gpu-frame-times.csv` 和 `summary.txt`。截图取自色调映射后的场景缓冲区。30 帧预热后，用 D3D12 时间戳采集 120 帧场景渲染及合成的 GPU 耗时，排除界面、截图回读、呈现和 CPU 等待。采集完成后最后写出摘要，包含采样数、中位数和 P95。

对比前后的版本时，在同一 GPU、驱动和构建配置上各运行至少两遍，记录对应提交号。先对照同一版本的截图和时间波动；只有变化大于重复采集的波动时，才归因于改动。每次使用新输出目录，保留历次图片和原始样本。

### 网格、动画与资源

- 内置平面、立方体、球体、圆柱、圆环和金字塔等程序化网格。支持读取 FBX 静态和骨骼网格、基础 OBJ 网格以及 DDS 纹理。
- 骨骼动画支持关键帧插值、骨骼层级姿态计算和 GPU 蒙皮。内置 [LoopCharacter.fbx](Content/Animation/LoopCharacter.fbx) 在默认场景中按帧时间循环播放，当前每个骨架最多使用 64 根骨骼。
- 资源浏览器支持目录浏览与管理、资产名称筛选，以及创建、打开和删除 `.gy` 蓝图资产。新建和保存的蓝图资产使用 `.gy` 后缀。默认场景和模型放置由 [DefaultScene.cpp](Source/GYEngine/Engine/Core/DefaultScene.cpp) 驱动。
- 在 **Browse Editor** 左侧右键目录行并选择 **New Folder**，可在该目录下创建文件夹。在左侧目录树或右侧资源列表的空白处右键，**New Folder** 会使用当前选中的目录。输入名称并按 Enter 或点击 **Create**，编辑器会创建并选中新文件夹。
- 在资源浏览器选中目标目录并点击 **Import Asset...**，可将三角网格 OBJ、当前引擎支持的静态或动画 FBX、以及单张 2D 或立方 DDS 纹理封装为带类型的 `.gy`。导入包可以独立读取，源文件可保存在项目外。同目录同名资产会提示冲突。
- 双击已导入的资源可在 **Asset Preview** 中查看。纹理支持缩放和立方图选面。网格支持拖动旋转和滚轮缩放，骨骼网格还可以在层级树或关节上选中骨骼，并播放、暂停或拖动动画时间轴。
- **Browse Editor** 也直接列出 Content 内的 WAV 和 `.gyprefab`。双击 WAV 可查看波形、时长、采样率、声道和位深，并用 **Play**／**Stop** 试听受支持的 PCM 音频。双击预制体可在 **Asset Preview** 查看 Actor、位置、缩放、碰撞信息、资源引用和线框布局。要在关卡里实例化预制体，使用 **Edit → Place Prefab…**。
- 在资源浏览器的目标目录选择 **New Material** 可创建 `.gy` 材质。双击打开 **Material Editor**，可预览材质球并调整底色、粗糙度、金属度及贴图。**Apply to Selection** 将当前参数应用到面板显示的目标对象的第一个材质槽。**Save** 写入材质包，并刷新当前场景内已使用此材质的槽。新导入的贴图在编辑器下次启动时登记到场景渲染。
- 在场景或 OutLine 中选中不透明的 Static Mesh 或 Skeletal Mesh，打开 **DetailsEditor → Materials**，在对应的 **Slot** 下拉框中选择项目 Content 内的材质。若该材质正在编辑，分配时会使用当前未保存的参数。材质会立即应用到该槽，保存 Level 后，重新打开关卡会恢复分配。
- 场景代码通过 `GCustomMesh::CreateMesh` 或 `GSkinnedMesh::CreateMesh` 读取 `.gy` 模型路径。纹理在编辑器启动时登记，材质使用类似 `Texture/Brick.gy` 的 Content 相对路径。FBX 的外部 DDS 贴图可单独导入到模型所在目录，保留原贴图文件名的主干。

### 对象反射与蓝图

- 引擎以 `CWorld` 组织场景，使用 Actor、组件和变换描述对象。构建工具生成类、属性与函数的反射信息，供详情面板和蓝图使用。
- 蓝图编辑器支持创建事件与函数节点、连接引脚、保存图以及编译可达节点。工具栏的 `Simulation Play` 会模拟执行 `Begin` 和一次 `Tick` 事件。

### 关卡资产

- [Content/Levels](Content/Levels/) 存放默认展厅 `Gallery.gylevel` 和五个光照测试关卡。普通启动加载展厅。**Scenes** 菜单与 **Browse Editor → Content → Levels** 打开同一批关卡资产。
- **Scenes → New Level** 在独立窗口创建带地面和基本光照的关卡。**Open Level…** 在当前窗口切换关卡，保留面板布局；有未保存的场景改动时可保存、放弃或取消。目标文件无法加载时会留在当前关卡。**Save Level** 或 `Ctrl+S` 保存当前关卡，**Save Level As…** 写入指定位置。
- 每个 `CWorld` 加载一个关卡。关卡保存放置面板中的对象、内置网格、导入模型、灯光、天空和雾，以及各类型支持的变换、材质实例参数、资源引用和编辑器相机视角。遇到其他 Actor 类型会提示对象名称。操作手柄、选中状态和窗口布局属于编辑器会话。
- 光照测试场景自带的静态反弹数据只用于匹配的布局和灯光。修改后可在 **Lighting → Indoor Bake** 中重新烘焙，应用结果后再保存关卡。重开关卡时会核对烘焙数据与场景是否匹配。
- `GYEngine.exe --open-level <file.gylevel>` 可直接启动到关卡。`GYEngine.exe --level-baseline <file.gylevel> <new-output-directory> [levels-to-switch-through...]` 使用关卡保存的相机采集图像和 D3D12 时间戳。可选路径用于在同一个隐藏窗口中连续切换关卡，采集最后成功加载的场景。
- `GYEngine.exe --play-baseline <file.gylevel> <new-output-directory>` 在后台执行两轮 Play 和 Stop，核对同一窗口、输入隔离及未保存编辑状态的恢复，然后采集编辑场景图像和 D3D12 时间戳。
- `GYEngine.exe --editor-baseline <file.gylevel> <new-output-directory>` 在后台验证重命名、复制、组移动、网格吸附和撤销重做，并输出 `editor-checks.txt`。带 `--project <file.gyproject>` 时也验证预制体放置。
- 开发时可用 `GYEngine.exe --export-preset-level <gallery|material|outdoor|indoor|indoor-alt|advanced> <new-file.gylevel>` 从代码中的参考布局重新导出到一个新文件。原有 `--lighting-baseline` 继续使用代码中的参考布局采集对照。

## 引擎架构

`WinMain` 负责消息循环。Windows 层处理窗口、输入和尺寸变化，`CWindowsEngine` 统一初始化场景和编辑器，并在每帧更新对象。渲染层读取相机、网格、材质和动画姿态，更新 GPU 资源并执行绘制。

```mermaid
flowchart LR
    Loop["WinMain 与 Windows 消息"] --> Tick["CWindowsEngine 帧更新"]
    Tick --> World["CWorld、Actor 和组件"]
    World --> Draw["D3D12 场景渲染"]
    Draw --> Compose["线性 HDR 合成、色调映射与抗锯齿"]
    Compose --> Editor["Dear ImGui 编辑器绘制"]
    Editor --> Present["DXGI 交换链呈现"]
```

### 解决方案工程

| 工程 | 职责 |
| --- | --- |
| [GYEngine](Source/GYEngine/) | Windows 入口、场景与动画运行时、D3D12 渲染管线及编辑器 |
| [GYEngineCore](Source/GYEngineCore/) | 引擎根目录、资源路径、日志路径等基础设施 |
| [GYCoreObject](Source/GYCoreObject/) | 对象与组件构造、归档、反射描述和脚本指令执行 |
| [GYBuildTool](Source/GYBuildTool/) | 扫描反射标记并生成构建所需的 C++ 代码 |
| [GYAssetHandle](Source/GYAssetHandle/) | `.gy` 蓝图及导入资源包的创建、读取、保存和管理 |
| [GYMeshImportExportTool](Source/GYMeshImportExportTool/) | 通过随工程提供的 Autodesk FBX SDK 读取网格、骨骼和动画数据 |
| [SimpleBaseLibrary](Source/SimpleBaseLibrary/) | 数学、日志、文件和委托等基础工具 |

### 源码和资源入口

| 想查看的内容 | 入口 |
| --- | --- |
| 程序入口和窗口生命周期 | [GYEngine.cpp](Source/GYEngine/Engine/GYEngine.cpp)、[WindowsEngine.cpp](Source/GYEngine/Engine/Platform/Windows/WindowsEngine.cpp) |
| 默认场景和对象组织 | [DefaultScene.cpp](Source/GYEngine/Engine/Core/DefaultScene.cpp)、[World.h](Source/GYEngine/Engine/Core/World.h) |
| 视口导航和屏幕拾取 | [Camera.cpp](Source/GYEngine/Engine/Core/Camera.cpp)、[CollisionSceneQuery.cpp](Source/GYEngine/Engine/Collision/CollisionSceneQuery.cpp) |
| 动画更新 | [Animation/](Source/GYEngine/Engine/Animation/) |
| 渲染阶段和着色器 | [RenderingPipeline.cpp](Source/GYEngine/Engine/Rendering/Core/DirectX/RenderingPipeline/RenderingPipeline.cpp)、[Shaders/](Shaders/) |
| 编辑器工具 | [EditorEngine/](Source/GYEngine/EditorEngine/) |
| 示例资源和开发约定 | [Content/](Content/)、[AGENTS.md](AGENTS.md) |
