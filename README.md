# PhotoStereo 单张照片立体化课程项目

使用 **C++17 + OpenCV + ONNX Runtime**，把普通照片转换为带相对远近关系的立体照片。面向课程演示和计算机视觉入门：读取图片、估计深度、合成左右眼视图、生成红青立体图。

这里的“3D”指双眼立体显示，不是可以任意旋转的完整三维模型。红青图需戴左红右青眼镜观看；直接在普通屏幕上看会有颜色重影。

## 已实现功能

- 读取 JPG/PNG 等 OpenCV 支持的图片，包括中文文件路径。
- 调用预训练 Depth Anything V2 Small ONNX 模型，在 CPU 上估计相对深度。
- 按深度产生水平视差，使用近景优先处理遮挡，使用 OpenCV Telea 方法近似填补空洞。
- 输出左右眼图、红青图、左右并排图、16 位归一化深度图、彩色深度图和对比图。
- 中文 Windows 界面提供“打开图片”“保存结果”“开始/停止摆动”“重置参数”按钮。
- 立体强度和焦平面双滑块；焦平面 0–1 调整位于屏幕平面的相对深度，默认 0.5。
- 左右摆动预览：缓存九个合成视角，普通屏幕上即可观察动态视差，不需要红青眼镜。
- 保存时选择父文件夹，自动创建“图片名＋时间”的独立结果目录，避免覆盖已有导出。
- 提供命令行处理、运行统计、合成算法测试和真实模型验证脚本。

## 本机验证

2026-12-02 已使用本机 **Visual Studio Community 2026 / MSVC 19.51 / x64 Release 和 Debug** 实际编译和运行；OpenCV 5.0.0、ONNX Runtime 1.20.1 CPU。

公开芦荟样例推理约 **239 ms**（单次测量，仅模型推理，不含加载、文件读写、立体合成）。已通过 CTest，以及真实模型、8 个 PNG 尺寸、深度有限且非常量、左右视图不同、无效参数处理检查。预览窗口已完成启动与自动关闭检查。

还已在 Visual Studio 窗口内执行“生成解决方案”（3 成功、0 失败），并以 Ctrl+F5 成功打开图片预览。详细证据见 [验证记录](docs/validation.md)。

本次交互升级也已通过 Release/Debug 编译、算法测试、真实模型焦平面检查，以及桌面选图、保存、取消、错误恢复、重置和摆动操作。详见 [交互升级验证记录](docs/interactive-validation.md)。

## 环境与安装

- Windows x64，Visual Studio 2026，安装“使用 C++ 的桌面开发”和 CMake 工具。
- 官方 Windows OpenCV 包，需包含 `opencv_world` 的头文件、LIB 和 DLL。本机已安装 5.0.0。
- Windows PowerShell 或 PowerShell 7；下载需要网络连接。

在项目根目录打开 PowerShell：

```powershell
# 首次运行先下载模型和推理库，再生成 Visual Studio 工程并编译。
.\scripts\setup.ps1
.\scripts\build.ps1
.\scripts\run.ps1
```

`setup.ps1` 把微软 NuGet 运行库保存在 `_deps`，模型保存在 `models`，并校验固定 SHA256。它使用直连，不修改系统代理。上游变化或网络不可用会明确报错。

`build.ps1` 自动定位 Visual Studio，读取环境变量 `OpenCV_DIR` 或 `opencv`。如需指定：

```powershell
.\scripts\build.ps1 -OpenCVDir 'C:\opencv\build\x64\vc16\lib'
```

这里应填写包含 `OpenCVConfig.cmake` 的目录。编译后会把需要的 DLL 复制到 EXE 旁边，不要求手动修改系统 PATH。

## 在 Visual Studio 中编译和运行

1. 执行 `.\scripts\open-vs.ps1`，或双击 `build\PhotoStereo.slnx`。
2. 配置选择 **Release / x64**。
3. 将 `photo_stereo` 设为启动项目（生成工程已配置此项）。
4. 菜单“生成 → 生成解决方案”，或按 **Ctrl+Shift+B**。
5. 按 **Ctrl+F5** 运行。默认读取附带的芦荟照片，弹出中文操作窗口。

生成工程的调试工作目录已设为项目根目录，默认模型、样例路径可直接使用。源码修改应在 `src` 中进行；CMake 生成的工程配置可重新生成。

## 使用自己的照片

运行后直接点击 **“打开图片”**，在系统对话框中选择 JPG、PNG 等图片，无需修改 Visual Studio 启动参数。取消选图或选到损坏文件时保留原图；成功换图后只重新计算一次深度，调节滑块时复用深度图。

界面操作：

- **立体强度**：控制左右眼位移大小，0 表示不产生视差。
- **焦平面**：0 对应较远位置，1 对应较近位置；位于所选深度的物体保持零视差。它是显示深度位置，不是相机光学对焦或模糊效果。
- **开始/停止摆动**：在完整照片的多个合成视角间摆动；停止后回到四格对比图。
- **保存结果**：选择保存位置，在新建的独立子目录中保存 8 张静态 PNG 和 `run.json`。摆动仅用于预览，本版本不导出动画。
- **重置参数**：恢复强度 24、焦平面 0.5，并停止摆动。
- 快捷键 **O** 打开、**S** 保存、**W** 切换摆动、**R** 重置、**Q/Esc** 退出。

也可以继续使用命令行：

```powershell
.\scripts\run.ps1 -InputImage 'D:\照片\风景.jpg'

# 不打开窗口，处理后退出。
.\scripts\run.ps1 -InputImage 'D:\照片\风景.jpg' -Strength 16 -NoGui

# 调整焦平面并以摆动模式启动界面。
.\scripts\run.ps1 -InputImage 'D:\照片\风景.jpg' -Focus 0.65 -Wiggle

# 直接使用编译后的程序。
.\build\Release\photo_stereo.exe --input samples/aloe.jpg --model models/depth_anything_v2_small.onnx --output outputs/demo --strength 24 --no-gui
```

参数：`--input` 输入文件；`--model` ONNX 权重；`--output` 保存位置；`--strength` 双眼位移的像素尺度，范围 0–128，默认 24；`--focus` 焦平面，范围 0–1，默认 0.5；`--no-gui` 无界面直接导出；`--wiggle` 以摆动模式启动图形界面。`--wiggle` 和 `--no-gui` 不能同时使用。输入过小时强度不能大于处理后的图片宽度。`--help` 查看说明。

输入宽度超过 640 时等比例缩小，便于课程演示。网络输入按模型尺寸缩放，当前权重是 518×518，最后把预测深度映射回处理后的图片尺寸。

## 输入输出示例

输入为随附的 `samples/aloe.jpg`。运行 `.\scripts\run.ps1 -NoGui` 后，以下文件会写入 `outputs/demo/`。使用图形界面时，点击“保存结果”选择位置。

| 文件 | 内容 |
|---|---|
| `original.png` | 等比例缩小后的原图 |
| `depth.png` | 16 位归一化相对深度；不是以米为单位的测距结果 |
| `depth_color.png` | 彩色深度可视化 |
| `left.png`、`right.png` | 合成的左右眼图 |
| `anaglyph.png` | 左红右青的立体图 |
| `sbs.png` | 左右眼并排图 |
| `comparison.png` | 原图、深度、红青图、右眼图的对比 |
| `run.json` | 输入尺寸、强度、焦平面、推理耗时、深度范围等统计 |

图形界面需要点击“保存结果”或按 S 才会导出；每次导出创建独立文件夹。无界面命令行仍直接写入 `--output` 指定的目录，重复使用同一目录会覆盖同名结果。

可以直接双击 `build/Release/photo_stereo.exe`。程序会从当前工作目录或 EXE 附近寻找模型和默认样例，因此保留现有项目目录结构即可。

## 结构与验证

```text
src/             主程序、深度推理、立体合成、图片处理、Windows 界面
tests/           合成算法测试
scripts/         依赖准备、VS 编译、运行、验证、打开 VS
models/          权重及来源说明
samples/         公开样例图片及来源
docs/            本机验证记录
_deps/           下载的第三方 C++ 依赖
build/           Visual Studio 解决方案、编译结果与日志
outputs/         图片输出与统计
```

```powershell
.\scripts\build.ps1       # MSBuild 编译并运行 CTest
.\scripts\verify.ps1      # 真实模型和文件输出检查
```

限制：单张图看不到的区域只能近似补全，物体边缘可能有拉伸或涂抹；玻璃、细线和复杂遮挡可能估计不准。当前模型负责相对远近，未验证测距准确度。尚未进行实际红青眼镜观看的主观效果验收。

主要源码：`main.cpp` 负责启动参数；`photo_document.cpp` 负责换图与保存；`photo_window.cpp` 负责中文界面和摆动预览；`stereo.cpp` 负责像素投影与立体合成。摆动展示的是合成视差，不能观察到原照片没有拍摄的物体背面。

## License 与参考来源

本项目原创代码采用 [MIT License](LICENSE)。第三方依赖、模型和样例素材沿用各自的授权条款。安装脚本将 ONNX Runtime 的许可证保存到 `_deps/onnxruntime/THIRD_PARTY_LICENSE.txt`。Depth Anything V2 Small 模型采用 Apache-2.0，详见[模型说明](models/README.md)和[样例来源](samples/README.md)。

- [Depths-CPP：C++ 深度估计参考及 ONNX 文件来源](https://github.com/Geekgineer/Depths-CPP)
- [Depth Anything V2：原始模型](https://github.com/DepthAnything/Depth-Anything-V2)
- [ONNX Runtime 官方安装说明](https://onnxruntime.ai/docs/install/)
- [OpenCV](https://github.com/opencv/opencv)

本项目由课程项目作者确定需求和设计方向，使用 AI 辅助编写、调试和验证 C++ 代码。推理模块参考了 Depths-CPP 的实现思路。
