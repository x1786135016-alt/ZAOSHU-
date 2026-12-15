# 光阶 HDR · LightstepHDR

在 Windows 11 开启 HDR 后，调整桌面上 SDR 内容的 Gamma 曲线和参考白亮度。中文面板可以对比不同曲线在同一灰阶下的相对亮度，托盘菜单可以快速切换预设和恢复原生显示。

**Windows 11 x64**　·　**[下载最新版本](https://github.com/x1786135016-alt/ZAOSHU-/releases/latest)**　·　[使用说明](LightstepHDR/使用说明.md)　·　[从源码构建](LightstepHDR/src/README.md)

![光阶 HDR 中文控制面板及曲线预览](LightstepHDR/src/preview.png)

## 快速开始

1. 打开 [最新发行版](https://github.com/x1786135016-alt/ZAOSHU-/releases/latest)，展开 **Assets**。只想使用软件，下载 `LightstepHDR-1.1.0-win-x64.zip`。想同时获取程序和源码，下载 `LightstepHDR-1.1.0-win-x64-with-source.zip`。任选一个即可。可用同页的 `SHA256SUMS.txt` 核对 ZIP 的 SHA-256 值，核对后解压。
2. 退出其他桌面 Gamma 校正工具和 Browser Gamma Fix，在 Windows 显示设置中开启 HDR。
3. 在解压后的文件夹中双击 `LightstepHDR.exe`，按 Windows 提示确认管理员权限，无需安装。第一次使用建议从 **Gamma 2.2** 和 **亮度跟随系统** 开始。需要同步 Chrome 时，确认 **同步 Google Chrome** 已打开。
4. 保存正在进行的工作，再点击 **应用校正**。切换时桌面窗口管理器可能重新启动，屏幕会短暂变黑。
5. 关闭窗口可收至托盘。需要撤销时，在托盘菜单选择 **恢复原生并退出**。直接退出可能保留已应用的效果。

## 控制项

| 功能       | 可选设置                                                     |
| ---------- | ------------------------------------------------------------ |
| Gamma 曲线 | 2.0、2.2、2.4、线性测试或自定义数值                          |
| SDR 亮度   | 跟随系统、目标参考白亮度（nit）或兼容倍率                    |
| 显示状态   | 支持混合 HDR 和 SDR 屏幕，可跟随 HDR 开关暂停或恢复校正      |
| 浏览器同步 | Google Chrome 和 Microsoft Edge 可分别开关。程序留在托盘时会检测后启动的浏览器和重建的图形进程 |
| 高级设置   | 多平面叠加（MPO）、透明度补偿、登录启动及延迟、原始着色器导出 |

## 兼容性与验证

程序会校验系统着色器，校验不通过时不会应用曲线。桌面校正作用于整个桌面，混合显示时 SDR 屏也可能受到影响。独占全屏或自行处理颜色的应用可能绕过桌面校正。

浏览器同步适用于 Gamma 2.2、2.4 和线性测试。支持的 x64 版本如下，程序会分别校验实际加载的 DLL。一个浏览器不兼容时，另一个仍可同步。

| 浏览器         | 支持的版本                   |
| -------------- | ---------------------------- |
| Google Chrome  | 159.0.8154.58                |
| Microsoft Edge | 156.0.4314.50、156.0.4314.58 |

应用后请查看对应开关下的状态。显示“等待 Chrome 启动”时可直接打开 Chrome。显示“Chrome 已同步”但原页面未变化时，请刷新页面。浏览器升级后如显示版本不受支持，将跳过该浏览器。

程序未做数字签名。桌面与浏览器校正只作用于运行中的进程，不替换磁盘上的系统 DLL 或浏览器文件。手动更改 MPO 会修改系统注册表，登录启动默认关闭。

可在 PowerShell 中运行只读自检。退出码为 0 表示桌面着色器或对应浏览器的版本及文件校验通过。自检不会应用颜色设置，也无法代替实际屏幕效果测试。

```powershell
(Start-Process .\LightstepHDR.exe -ArgumentList '--check' -Wait -PassThru).ExitCode
(Start-Process .\LightstepHDR.exe -ArgumentList '--check-chrome' -Wait -PassThru).ExitCode
(Start-Process .\LightstepHDR.exe -ArgumentList '--check-edge' -Wait -PassThru).ExitCode
```

## 项目来源

- [dwm_eotf_rs v0.19.2](https://github.com/SERGEYDJUM/dwm_eotf_rs/tree/v0.19.2) 提供曲线、亮度与透明度补偿计算。
- [Fuck sRGB v1.2.0](https://github.com/HiBluey/Fuck-sRGB/tree/v1.2.0) 提供桌面着色器校验、应用和浏览器同步功能。
- Chrome 校正数据基于 [Browser Gamma Fix v0.9.2](https://github.com/mrsaliericz/browser-gamma-fix/tree/v0.9.2) 的只读分析结果。

上游版权声明与第三方许可见 [NOTICE.txt](LightstepHDR/src/NOTICE.txt)。
