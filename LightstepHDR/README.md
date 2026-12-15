# 光阶 HDR 1.1.0

Windows 11 x64 免安装版。在开启 HDR 的桌面上调节 SDR 内容的 Gamma 曲线和参考白亮度。

**[下载 ZIP 压缩包](./LightstepHDR-1.1.0-win-x64.zip?raw=1)** · [校验值](./SHA256SUMS.txt)

![光阶 HDR 中文控制面板与曲线预览](./preview.png)

## 快速开始

1. 解压 ZIP，退出旧版和其他 Gamma 校正工具，在 Windows 显示设置中开启 HDR。
2. 运行 `LightstepHDR.exe`。程序未做数字签名，打开控制面板需要管理员权限。
3. 初次使用建议选择 **Gamma 2.2**，将 SDR 亮度设为 **跟随系统**。
4. 保存工作后点击 **应用校正**。切换时桌面窗口管理器可能重启，屏幕会短暂变黑。
5. 关闭窗口后程序会收至托盘。想撤销校正时，右键托盘图标选择 **恢复原生并退出**。

多屏环境中的 SDR 显示器也可能受到影响。Chrome 和 Edge 的同步功能可分别开关，支持通过文件校验的 Chrome x64 159.0.8154.58 和 Edge x64 156.0.4314.50、156.0.4314.58。其他浏览器版本会跳过同步。

压缩包内的 `使用说明.md` 介绍了各项设置及恢复步骤，`NOTICE.txt` 包含上游项目和许可信息。

## 校验下载

在下载目录的 PowerShell 中执行下方命令，将结果与本目录的 `SHA256SUMS.txt` 对照。压缩包内另附程序本身的 SHA-256 校验值。

```powershell
Get-FileHash .\LightstepHDR-1.1.0-win-x64.zip -Algorithm SHA256
```
