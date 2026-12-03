# 在 Visual Studio 2022 中打开、编译和运行

## 1. 准备环境

使用 Visual Studio 2022（Community 社区版即可），安装“使用 C++ 的桌面开发”工作负载，包含 MSVC v143 和 Windows 10/11 SDK。

此解决方案是原生 `.sln` / `.vcxproj` 工程，不需要 CMake、Python、额外下载依赖库，也不需要手动设置库路径。

## 2. 打开

将整个项目解压，然后双击根目录的 **PotteryGallery.sln**。不要仅打开某个 `.cpp` 文件。

在右侧“解决方案资源管理器”中，会看到唯一的应用项目 **PotteryGallery**。源码、几何、渲染、着色器、文档和第三方依赖已经分组。

## 3. 编译和运行

1. 顶部选择 **Debug** 和 **x64**。
2. 点击“生成 → 生成解决方案”，或者按 **Ctrl + Shift + B**。
3. 生成成功后按 **F5**，打开展览馆，并可设置断点调试。
4. 想直接运行而不进入调试，按 **Ctrl + F5**。

如果没有自动选中启动项目，右键 PotteryGallery，选择“设为启动项目”。

调试输出目录为 `vs-bin/x64/Debug/`。切换为 Release 后，输出目录为 `vs-bin/x64/Release/`。构建时会自动把着色器和字体复制到程序旁边。

首次完整编译需要编译项目自带的 GLFW、GLAD 和 ImGui；后续仅修改你的代码时一般只编译发生变化的文件。

## 4. 修改示例

- 打开 Source / Geometry 中的 geometry.cpp，修改 profiles 中的半径值，按 F5 重新生成后观察新瓶型。
- 打开 Source / Application 中的 main.cpp，调整展台位置或移动速度。
- 打开 Shaders 中的 gallery.frag，修改卡通明暗分档。修改后先停止调试，再按 F5；项目已设置着色器更新规则，会把修改文件复制到输出目录。

## 5. 常见问题

**提示找不到 v143 工具集：**在 Visual Studio Installer 中为 Visual Studio 2022 添加“使用 C++ 的桌面开发”，确认安装 MSVC v143。

**提示 Windows SDK 不存在：**在 Installer 中安装一个 Windows 10/11 SDK，然后右键解决方案选择“重定目标解决方案”。项目使用通用 SDK 版本 10.0，通常会选用本机安装版本。

**提示 OpenGL 3.3 窗口创建失败：**需要更新显卡驱动并确认显卡支持 OpenGL 3.3。

**首次打开询问是否信任或升级工程：**项目为本次生成的本地源码工程；按你电脑的 Visual Studio 提示处理。建议使用 Visual Studio 2022。

原有 CMake 编译方式和预编译 bin 程序仍可使用，两种构建方式的源码相同。
