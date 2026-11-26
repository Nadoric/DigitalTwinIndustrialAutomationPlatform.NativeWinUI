# WPF 功能对照

参考目录：`D:\WorkSpace\Codex\DigitalTwinIndustrialAutomationPlatform.NativeWpf`。目标目录直接更新，界面保留 WinUI 玻璃风格。全部应用逻辑为 C++20 / C++ WinRT，OpenCV 5.0.0 直接接口。

| 功能 | C++ 实现 | 验证 |
|---|---|---|
| 原图、灰度、滤波、边缘、轮廓、形态学、模板、直方图 | Vision.cpp / MainWindow.Layout.cpp | 原生与真实 UI |
| 配方、中文路径、产品建档、同编号刷新、同名拒绝、部分导入错误报告 | Storage.cpp / MainWindow.Actions.cpp | 原生与 UI |
| 相机枚举、稳定设备标识、预览、采样、拍照建档 | Cameras.cpp / MainWindow.Devices.cpp | 枚举与 UI；硬件需现场验证 |
| 手动六种 YOLO 任务、UTF-8 类别、标注图、JSON | Native/src/Yolo.cpp / MainWindow.Features.cpp | 真实 ONNX、YOLO26n、UI |
| 自动三引擎、独立参数、类别映射、ROI、IoU 轨迹、漏检保留、模型指纹 | Configuration.cpp / Yolo.cpp / Workflow.cpp | 原生算法与自动闭环、UI |
| 稳定空场、逐件到料、驻留去重、异常锁定、人工复位 | Workflow.cpp / MainWindow.Devices.cpp | 真实 TCP / 沙盘状态机 |
| TCP v1、v2 身份反馈、分帧、确认 / 完成超时、取消 | RobotClient.cpp / Execution.cpp | Winsock 回环分片反馈 |
| 独立沙盘双向管道、心跳、远端状态、JPEG、默认样本循环、有限图片回放 | Execution.cpp / Workflow.cpp | 独立沙盘进程端到端 |
| 可选只读遥测、有限队列、慢消费者隔离 | Telemetry.cpp | 消费者缺席时发布不阻塞 |
| 逐件日志、图片、不可变参数指纹、筛选 / 分页 / 统计、旧日志 | History.cpp / MainWindow.Features.cpp | 原生与 UI |
| CSV 公式转义、ZIP 证据、图片天数 / 容量策略 | History.cpp | 原生导出、图片留存、UI |

`wpf-reference-sha256.json` 保存迁移时读取的参考源码指纹，用于确认参考项目未被修改。当前应用使用独立 NativeWinUI 数据目录，历史页可读 WPF 历史；产品 JSON、配方、自动参数及联动协议保持兼容。物理相机、实体机器人、PLC 驱动和运动坐标标定仍需对应设备与现场集成。
