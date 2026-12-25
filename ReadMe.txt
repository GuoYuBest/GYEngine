GYEngine

构建编辑器

1. 使用 Visual Studio 2022 和 Desktop development with C++ 工作负载，安装 MSVC v143 和 Windows 10 或 11 SDK。
2. 打开 GYEngine.sln，选择 Debug | x64，生成解决方案。
   同样可以在 Developer PowerShell 中运行
   msbuild GYEngine.sln -m -p:Configuration=Debug -p:Platform=x64
3. 启动 Binaries\Win64\GYEngine.exe。程序按可执行文件位置查找 Content 和 Shaders，运行日志与用户界面布局写入 Saved。

构建会先编译 GYBuildTool，再将反射代码生成到 Intermediate\x64\Debug\CodeReflection。
当前验证配置为 Debug | x64。

模块

- GYEngineCore 负责引擎公共路径等基础设施。
- GYCoreObject 负责对象、反射与脚本执行。
- GYAssetHandle 负责资产包读写。已有 .rz 资产继续使用原有格式。
- GYMeshImportExportTool 负责网格导入导出，使用随工程提供的 Autodesk FBX SDK。
- GYBuildTool 负责生成反射代码。
- GYEngine 负责 Windows、D3D12 和编辑器入口。
- SimpleBaseLibrary 为工程共用的底层库。
