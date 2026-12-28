# GYEngine 的 Rider 代码导航

在 Rider 2025.3 打开游戏的解决方案。对 TypeScript 中的 `GYEngine.setActorRotation` 或 `engine.d.ts` 里的声明执行 **Go to Declaration or Usages**，即可跳到 C++ 绑定对应的回调。插件根据项目关联的引擎源码解析 `ProjectScript.cpp` 里的绑定。只有发布版可执行文件的项目需要先关联带源码的引擎，才能跳到源码。

- `src/main/java/` 实现 Rider 导航和脚本 API 到原生回调的解析。
- `src/main/resources/META-INF/plugin.xml` 注册 Rider 的导航扩展。
- `BuildPlugin.ps1` 使用本机 Rider 自带的 JDK 和平台库编译插件。

在仓库根目录运行以下命令。产物位于 `Saved/RiderNavigation/GYEngineRiderNavigation.jar`，可以通过 Rider 的 **Settings → Plugins → Install Plugin from Disk** 安装。

```powershell
.\Tools\RiderNavigation\BuildPlugin.ps1 -RiderHome "C:\Program Files\JetBrains\JetBrains Rider 2025.3.3"
```
