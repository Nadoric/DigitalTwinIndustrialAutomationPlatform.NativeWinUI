# 数字孪生工业自动化平台 · 纯 C++ / WinUI 3

项目的界面、业务流程、产品库、相机采集、图像处理和机器人通信均使用 C++20 实现。界面通过 C++/WinRT 创建真正的 WinUI 3 控件，所有布局和事件均在 `.cpp` / `.h` 中维护。项目不使用 C#、.NET、P/Invoke、C++/CLI 或 OpenCvSharp。

OpenCV 固定使用 `D:\opencv\5.0.0\opencv`，直接调用 `cv::Mat`、`cv::VideoCapture`、`cv::GaussianBlur`、`cv::findContours`、`cv::contourArea`、`cv::arcLength`、`cv::matchTemplate`、`cv::dnn::Net` 等 C++ 接口。图像以 `cv::Mat` 在模块之间传递，依靠 C++ RAII 管理生命周期。

## 打开与运行

使用 Visual Studio 打开根目录的 [DigitalTwinIndustrialAutomationPlatform.NativeWinUI.sln](DigitalTwinIndustrialAutomationPlatform.NativeWinUI.sln)，将 `DigitalTwin.WinUI` 设为启动项目，选择 `Debug | x64` 或 `Release | x64`，按 F5。

需要 Visual Studio 2026 C++ 桌面开发工具（MSVC v145）及 Windows SDK 10.0.26100.0。首次构建前运行 `RestoreDependencies.ps1`，或直接运行下列构建命令，由脚本恢复固定版本的原生开发包：

```powershell
.\Build.ps1 -Configuration Debug -Verify
.\Build.ps1 -Configuration Release -Verify
.\VerifyUi.ps1 -Configuration Release
.\VerifyNative.ps1 -Configuration Release
```

C++/WinRT `2.0.250303.1`、Windows App SDK `1.7.250909003` 和其 WebView2 元数据依赖 `1.0.2903.40` 下载到项目的 `packages` 目录。WebView2 元数据用于解析 WinUI SDK 类型，界面使用原生控件。C++ JSON 使用随源码提供的 nlohmann/json `3.12.0` 单头文件。

Debug 链接 `opencv_world500d.lib`，Release 链接 `opencv_world500.lib`，对应的 DLL 和视频编解码 DLL 自动复制到应用目录。也可以显式传入路径：

```powershell
.\Build.ps1 -Configuration Release -OpenCvRoot 'D:\opencv\5.0.0\opencv' -Verify
```

可执行文件：

```text
artifacts\bin\Release\DigitalTwinIndustrialAutomationPlatform.NativeWinUI.exe
artifacts\bin\Debug\DigitalTwinIndustrialAutomationPlatform.NativeWinUI.exe
```

应用采用非 MSIX、自包含 Windows App SDK 部署。发布时复制完整目录；不需要安装 .NET。目标电脑需要 Windows 10 1809 或更新版本，以及对应的 Visual C++ x64 运行库和相机驱动。面向其他电脑请发布 Release 配置。

```powershell
.\Publish.ps1
```

发布结果位于 `artifacts\publish\Cpp_Release_<时间>`。

## 源码结构

```text
WinUI/
  DigitalTwin.WinUI.vcxproj   C++ WinUI 桌面程序
  Main.cpp                   原生入口、控件元数据、应用生命周期
  MainWindow.h/.cpp          窗口、后台执行、cv::Mat 显示与关闭流程
  MainWindow.Layout.cpp      页面、控件、全部配方表单
  MainWindow.Actions.cpp     文件选择、产品库、导出、快捷键
  MainWindow.Devices.cpp     相机预览、采样、自动识别与机器人连接
  MainWindow.Features.cpp    YOLO、自动配置、逐件历史与证据页面
  MainWindow.Smoke.cpp       真实窗口自动验证与截图
Core/
  Core.h                     C++ 业务类型与接口
  Storage.cpp                产品 JSON、设置、索引、中文路径图像读写
  Recognition.cpp            双特征识别、采样调度、日志与报文
  RobotClient.cpp / Execution.cpp  TCP / 双向命名管道、分帧、反馈、心跳
  Configuration.cpp           模型参数、自动配置与 SHA-256 指纹
  Workflow.cpp                到料去重、输入回放、单工位执行闭环
  History.cpp                 逐件证据、查询统计、CSV / ZIP、图片留存
  Telemetry.cpp               有界异步只读遥测
  Cameras.cpp                DirectShow 设备名称及稳定标识枚举
Native/
  include/Vision.h           Settings、Statistics、Measurement、cv::Mat 接口
  src/Vision.cpp             OpenCV 原生算法
  src/Yolo.cpp               六种 YOLO 任务、ROI、轨迹及轮廓复核
  third_party/ultralytics/    C++ OpenCV-DNN 推理源码与原始许可
  DigitalTwin.Vision.Native.vcxproj  原生静态库（包含视觉和业务核心）
  OpenCV.props               指定 OpenCV 版本与 Debug/Release 链接
tests/
  Verify.vcxproj             原生 C++ 集成验证程序
  Main.cpp                   算法、存储、识别、真实 TCP 回环测试
ThirdParty/                  C++ JSON 单头文件与许可
tools/robot_tcp_simulator.py  可选的外部机器人模拟器
```

调用关系：`C++ WinUI 控件 → C++ 业务核心 / 静态库 → OpenCV C++ API`。原生程序入口没有 CLR 头，不加载 .NET 运行时。Python 模拟器只用于外部联调，应用和构建不依赖 Python。

## 功能与使用

1. 在“识别与分拣”打开图像或导入目录；文件列表支持按名称、路径搜索，并显示大小与创建时间。
2. 使用原图、灰度、滤波、边缘、轮廓、检测、形态学、模板匹配和直方图工具。支持适应窗口、实际像素显示、缩放及结果保存。
3. 在“视觉配方”编辑滤波、核尺寸、分割、阈值、Canny、梯度、边缘闭合、最小面积及模板通过分数。应用后建档和识别使用同一配方；阈值工具支持防抖预览。
4. 点击“滤波 + 轮廓测量”。只允许恰好一个有效目标建档；填写名称、目录后保存原图、处理图、二值图和产品 JSON。
5. 可加载现有产品库、载入样本及原配方、移出库索引。移出库不删除产品档案。保留历史产品 JSON 字段与字符串枚举格式；SchemaVersion 1 产品需要重新测量建档。
6. 扫描并选择相机，开始预览后采样，或“拍照建档”。打开前重新按稳定设备标识匹配，设备顺序变化不会静默选择其他相机。宽高为 0 时预览采用设备默认值，自动识别采用首个产品的参考分辨率。
7. “YOLO 识别”配置 ONNX、UTF-8 类别表、任务、输入尺寸、置信度和 NMS。支持检测、实例分割、姿态关键点、旋转框、分类、语义分割；标注图与 JSON 均可导出。默认附带 YOLO26n 模型，CPU / FP32 推理。
8. “自动识别与联动”选择轮廓、YOLO 或 YOLO + 轮廓复核。自动参数独立于手动参数，包含类别到产品 GUID 映射、归一化 ROI、频率、IoU 轨迹及漏检保留。配置保存模型与类别表 SHA-256，运行时核对内容。
9. “识别与分拣”的“执行设置”可选择默认独立沙盘、可选图片回放、TCP v2 反馈及稳定帧数。沙盘默认循环产品库原图并显式生成空场，无需相机；有限回放保持全部中间帧，结束后暂停沙盘。
10. 每次启动先等待稳定空场；稳定识别同一产品与轨迹只提交一次，稳定离场后才允许下一件。TCP v2 与沙盘等待 accepted → executing（可选）→ completed；异常停止后人工核对并复位，不自动重发。
11. “连续检测”查看 ROI 内目标、轨迹、置信度和最近提交报文。“运行追溯与统计”按逐件编号查询，可筛选日期、产品、执行端和结果，每页 200 项。详情提供原图、标注图、参数快照与指纹校验，支持全部查询 CSV 及选中件 ZIP。
12. 历史页可直接查看 WPF 日志或选择其他日志目录。旧版采样按旧版采样计数，发送和确认完成分开统计，仿真完成明确标记。图片留存默认 30 天 / 512 MB，仅清理追溯 PNG，保留业务记录和参数快照。

玻璃风格界面继续使用原生 Desktop Acrylic、半透明卡片、渐变描边和圆角按钮。工作区在宽窗口中并排显示图像和结果，窗口变窄时自动改为上下排列。相机分辨率、执行参数、建档字段和低频图像工具分别收纳在对应的按钮中；相机采集使用 `cv::VideoCapture` DirectShow。专用工业相机及实体机器人仍需现场联调。

双向沙盘操作见 [TWIN_LINK.md](docs/TWIN_LINK.md)，自动 YOLO 见 [AUTOMATIC_YOLO.md](docs/AUTOMATIC_YOLO.md)，TCP 协议见 [ROBOT_PROTOCOL.md](ROBOT_PROTOCOL.md)。网络写入仅代表发送，只有有效 completed 反馈计为完成；沙盘完成代表软件仿真入仓。相机、采样及推理在后台执行，取消等待当前原生调用返回，关闭窗口等待已开始的写入和设备线程结束。

## 快捷键

| 快捷键 | 操作 |
|---|---|
| Ctrl+O / Ctrl+Shift+O | 打开图片 / 导入目录 |
| Ctrl+S / Ctrl+W | 保存显示图 / 关闭图像 |
| Ctrl+Y / Ctrl+Shift+I | 手动 YOLO / 本地图像建档 |
| Ctrl+D / Ctrl+R | 检测 / 原图 |
| F5 / Shift+F5 / F6 | 预览 / 停止 / 采样 |
| Ctrl+0 / Ctrl+1 | 适应窗口 / 实际像素 |
| Ctrl+L | 文件搜索 |
| Ctrl+Shift+E | 导出人工检测 CSV |
| F1 / Esc | 使用说明 / 停止采样 |

## 数据与验证

继续使用 `%LOCALAPPDATA%\DigitalTwinIndustrialAutomationPlatform.NativeWinUI` 下的 `settings.json`、`recognition-automation.json`、`product-library.json` 、`yolo.json` 和 `run-logs` 运行日志。产品档案保存在用户选择的目录。原有数据不需要转成新格式。

`Build.ps1 -Verify` 执行原生集成测试，增加六种真实 ONNX 输出、实际 YOLO26n 图像识别、自动三引擎、到料去重、ROI / 轨迹、分片 TCP v2、逐件证据、CSV / ZIP、图片保留与模型变更拒绝，保留原有算法输出、参数拒绝路径、单目标测量、中文路径、配方与产品 JSON 往返、索引、五种识别结果、旧配方拒绝、取消、真实 Winsock 回环、自动识别发送规则、逐条日志和停止后的发送行为。

`VerifyUi.ps1` 启动真实 C++ WinUI 窗口，验证图像工具、配方控件、像素显示、文件筛选、产品保存与样本重载，以及 YOLO、自动配置、历史原图 / 标注图与证据导出，生成首页、工作区、配方、YOLO、自动配置与历史页截图。验证模式使用合成图像及独立数据目录，不修改日常产品索引与配置。

`VerifyNative.ps1` 检查应用源码中没有 C# 文件，并验证两个原生可执行文件均为 x64 PE32+、CLR 头为空。WinUI 验证还检查进程未加载 .NET 运行时。

报告和截图保存到 `artifacts\verification-cpp`。原有 `artifacts\verification` 下的样本与历史验证记录保留。

项目使用四空格、Allman 大括号和命名空间内部缩进；`.clang-format` 已配置。SDK 自动生成文件和第三方代码遵循各自的格式。

若安装了相邻的 `RobotVisionSortingTwin` 测试宿主，原生验证会通过随机命名管道启动隔离的真实沙盘状态机，验证两件入仓、驻留去重、预览、心跳、重复命令及执行中取消。该宿主属于独立沙盘项目，不是本应用运行依赖。WPF 参考项目只读，功能对照见 [WPF_PARITY.md](docs/WPF_PARITY.md)。

YOLO C++ 推理源码来源及许可随 `Native/third_party/ultralytics` 保存，模型来源见 `models`；发布包包含相应许可证、模型、文档和无硬件样例。

## 开源许可证

本项目的原创程序代码采用 [GNU 通用公共许可证第 3 版](LICENSE)，仅适用第 3 版，SPDX 标识为 `GPL-3.0-only`。

随附的 Ultralytics 推理代码和模型继续适用上游条款，见 [Ultralytics 许可证](Native/third_party/ultralytics/LICENSE)。其他第三方组件继续适用各自的许可证。
