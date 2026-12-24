# 模型来源

当前验证使用 Depth Anything V2 Small 的 ONNX 导出文件，原文件名 `vits.onnx`。

- 导出文件来源：https://github.com/Geekgineer/Depths-CPP/blob/main/models/vits.onnx
- 原始模型与说明：https://github.com/DepthAnything/Depth-Anything-V2
- 本项目文件名：`depth_anything_v2_small.onnx`
- 文件大小：99,007,802 字节。
- SHA256：`7446D5EFE45FDC46D81C58E0A1226C478A2776F7C84DA12C3E245A472F04FE7C`
- 官方说明中 Small 模型采用 Apache-2.0；模型授权独立于本项目代码。

`scripts/setup.ps1` 下载并检查上述哈希。权重不纳入源代码版本管理。若上游文件更新导致哈希不同，脚本会停止，需核对来源后再更新。

运行时使用从模型读取的固定输入尺寸；动态输入默认 518×518。预处理为 BGR→RGB、除以 255、ImageNet 均值/标准差、NCHW float32。输出为相对逆深度，较大值表示较近，不表示米数。
