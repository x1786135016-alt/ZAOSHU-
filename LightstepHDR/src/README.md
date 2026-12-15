# 光阶 HDR 源码

## 构建

使用 Windows 11 x64、PowerShell 7、Rust 稳定版的 x86_64-pc-windows-gnu 目标，以及 MSYS2 UCRT64 的 GCC 和 binutils。确保 cargo.exe、g++.exe、windres.exe 在 PATH 上。实测版本为 Rust 1.100.1、GCC 16.2.0 和 binutils 2.47。首次构建时 Cargo 会按 Cargo.lock 获取依赖。

从本目录执行以下命令。默认使用随附图标，输出为上一级目录中的 LightstepHDR.exe，构建产物放在上一级的 build-support 下。

```powershell
.\build.ps1 -Test
```

附加 `-Stage` 可把 EXE 输出到 `build-support`，适合旧版正在运行时使用。附加 `-Preview` 会用 GDI+ 重新生成图标和面板预览。测试只读检查本机的 dwmcore.dll 和受支持的浏览器 DLL，在临时构建目录中验证导出文件。测试不应用校正，不修改实际桌面、浏览器、MPO 或启动设置。若编译器不能处理中文路径，请把工具链放在纯英文路径下。

## 项目结构

- `vendor/eotf/patcher.rs` 来自 dwm_eotf_rs v0.19.2，保留原始曲线与透明度补偿计算。`engine/src/lib.rs` 将其编译为静态库，对经过校验的私有 DXBC 数据副本进行计算。未链接上游 Rust 的进程操作和托盘代码。
- `vendor/srgb` 源自 Fuck sRGB v1.2.0。桌面部分为 MinGW 启用原有兼容枚举路径，并增加自定义曲线和上一曲线。浏览器部分为 Chrome 和 Edge 分别管理版本表、文件校验和同步状态。
- `vendor/srgb/chrome-gamma-plan.h` 来自 [Browser Gamma Fix v0.9.2](https://github.com/mrsaliericz/browser-gamma-fix/tree/v0.9.2) 对 Chrome x64 159.0.8154.58 的只读分析。两项分析均通过严格校验。沿用上游 Gamma 2.2 和输出处理，补充本构建中经核对的 2.4 和线性曲线。仅使用已验证的 sRGB 缓存对象，保留原有回滚逻辑。更换版本时需重新核对完整数据。只修改版本号无法兼容新版。
- `curves.h` 合并两边的校验与曲线计算，要求六项 SDR 签名全部匹配并核对两种实现的标准模式输出。MPO 更改在应用失败时尝试回滚。
- `app.cpp` 调度控制面板、托盘和互斥的后台工作。`system.h` 负责显示器检测、偏好、MPO 和只读导出。`paint.h` 与 `dialogs.h` 实现界面。
- `check.cpp`、`tests.cpp` 验证曲线、还原、损坏数据拒绝、HDR 切换、独立浏览器开关、资源和导出。在已安装支持版本的机器上，还会只读核对 DLL 的 SHA-256、所有原始数据和曲线引用。EXE 的 `--check-chrome` 和 `--check-edge` 可分别自检浏览器版本和文件哈希。实际屏幕效果需要在相应版本和硬件上主动启用后验证。

上游来源和许可见 [NOTICE.txt](NOTICE.txt)。原版 README 介绍各自的独立工具，整合版的具体操作以 [使用说明](../使用说明.md) 为准。
