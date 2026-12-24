# 本机验证记录

日期：2026-12-02（Asia/Shanghai）。以下为真实运行记录，不代表立体显示效果的主观评分。

## Visual Studio 编译检查

- Visual Studio Community 2026，安装版本 18.10.12210.168。
- MSVC 19.51.36257.0 / v145，Windows SDK 10.0.26100.0。
- Visual Studio 自带 CMake 4.3.1-msvc1；生成器 `Visual Studio 18 2026`，架构 x64。
- OpenCV 5.0.0，使用电脑已有的官方 `opencv_world500`。
- ONNX Runtime 1.20.1 CPU，从微软官方 NuGet 获取 Windows x64 头文件、LIB、DLL。
- 执行 `scripts/build.ps1`，完整应用编译成功；测试通过 1/1。另以 `-Configuration Debug` 编译并运行测试，通过 1/1。
- 工程：`build/PhotoStereo.slnx`；程序：`build/Release/photo_stereo.exe`。
- 编译日志：`build/build-Release.log`；测试日志：`build/Testing/Temporary/LastTest.log`。
- 修复了执行环境默认临时目录的访问冲突，构建脚本使用 `build/temp`。
- MSBuild 多节点执行在当前执行环境中停滞，脚本使用 `/m:1 /nr:false` 后构建成功。
- 另在桌面 Visual Studio 中打开 `PhotoStereo.slnx`，以 Debug/x64 按 Ctrl+Shift+B 执行“生成解决方案”，输出为“3 成功，0 失败，1 最新，6 已跳过”，耗时 3.437 秒。跳过的是 CTest 的仪表板辅助项目和 ALL_BUILD，不是应用失败。

## 立体合成检查

先运行测试并确认未实现时失败，完成实现后通过：

- 零强度保持原图不动；焦平面保持不动。
- 近物体在左右眼图中产生相反方向的位移。
- 前景和背景投影到同一像素时，保留前景。
- 红青图使用左眼红通道、右眼蓝绿通道。
- 拒绝空图、尺寸不匹配、非法强度、非法焦平面、非有限深度。

## 真实模型检查

命令：`scripts/verify.ps1`。

- 图片：OpenCV `aloeL.jpg`，原始 1282×1110，处理为 640×554。
- 模型输入：518×518；CPU 执行。
- 首次正式验证推理耗时：239.410 ms。
- 深度输出范围：0.137215–5.180710（相对逆深度，无米制单位）。
- 非有限数：0。
- 左右眼图 L1 差异：21,842,200（日志按有限精度记录）。
- 8 个 PNG 均生成，尺寸检查通过；并排图 1280×554，对比图 1280×1108。
- 图片不存在、模型不存在、负强度三个错误路径均返回非零退出码。
- Debug 配置也完成 `scripts/verify.ps1 -Configuration Debug`，所有检查通过，模型推理 239.539 ms。OpenCV Debug 库会输出可选并行后端加载的 INFO 信息，内置后端正常继续执行，不影响结果。
- 已人工查看 `outputs/verification/comparison.png`，原图、深度、红青图与右眼图可正常打开。
- 使用中文输入文件名与中文输出目录再次运行成功。强度设为 0 时，`original.png`、`left.png`、`right.png` 的 SHA256 完全相同。

## 预览窗口检查

执行 `photo_stereo.exe --input samples/aloe.jpg --output outputs/gui-smoke --preview-ms 2000`。

程序成功完成推理，创建窗口和强度滑块，并按时退出，退出码 0。该项是窗口启动检查，不等同于手动拖动滑块和红青眼镜体验验收。

随后在桌面 Visual Studio 中按 Ctrl+F5，成功启动 Debug 程序。通过窗口检查确认原图、深度图、红青图、右眼图及强度 24 的滑块均可见；工程与预览窗口保持打开，供用户试用。

## 依赖来源和哈希

- NuGet：`https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.20.1/microsoft.ml.onnxruntime.1.20.1.nupkg`
- 包 SHA256：`9C32108E9A1C78B090A95C2A219F244DD5F067D4CAF68FB0F967103F3F20839C`
- Windows x64 DLL SHA256：`4CB41E89B8BF30578E1DD95E9C40292D61974A4BFCD666409302C4F0C5AA8CE0`
- 模型 SHA256：`7446D5EFE45FDC46D81C58E0A1226C478A2776F7C84DA12C3E245A472F04FE7C`
- 模型及样例来源见 `models/README.md`、`samples/README.md`。

微软 ONNX Runtime GitHub 发布地址本次返回 404；NuGet 下载成功。原始文件域名直连超时后，通过 GitHub 官方 Contents API 下载模型成功。未改动系统代理，也未采用 Visual Studio 内置的 ONNX DLL。

## 验证边界

本次结果证明本机能通过 Visual Studio 工具链编译并运行完整图片处理流程。没有测量深度真值误差，没有重建物体背面，没有完成红青眼镜下的主观效果验收。未执行 Git 命令或上传 GitHub，未创建项目许可证。
