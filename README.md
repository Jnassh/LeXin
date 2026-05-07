# EchoMate 中文交接文档

## 项目概述

EchoMate 是一个基于 `ESP32-P4-Function_EV_Board` 的多模态边缘 AI 伴侣机器人原型。当前固件使用 ESP-IDF 和 FreeRTOS 搭建本地闭环：

```text
Camera -> Vision AI -> Emotion Engine -> Dialogue -> UI / Audio / Motion
```

本阶段重点已经从底层硬件点亮推进到视觉 AI 验证：LCD、触摸、摄像头预览、人脸检测、情绪状态 UI 已经跑通。音频、麦克风、舵机硬件尚未到货，因此对应模块仍保持 stub 和接口预留。

## 开发环境与依赖

- 开发框架：`ESP-IDF v6.0`，满足项目最初要求的 `v5.5+`。
- 目标芯片：`esp32p4`。
- 推荐终端：Windows PowerShell。
- 默认串口：`COM3`，串口监视波特率 `115200`。
- 默认构建配置：`sdkconfig.defaults`。
- 稳定固件：2MB flash、single app 分区，用于日常回归和救援。
- 实验固件：16MB flash、`partitions_16mb.csv`，用于 ESP-WHO / ESP-DL 验证。
- PSRAM：已启用，`CONFIG_SPIRAM_SPEED_200M=y`。
- ESP Component Registry 依赖：
  - `espressif/esp32_p4_function_ev_board: ^5.2.0`
  - `espressif/human_face_detect: ^0.3.0`

ESP-DL 表情实验会通过组件依赖链使用 `esp-dl`。当前工程已包含 ESP-IDF v6 兼容处理，例如 `main/compat/esp_dl_mbedtls_compat/mbedtls/aes.h`。

## 硬件平台与当前 bring-up 状态

| 模块 | 当前状态 | 说明 |
| --- | --- | --- |
| LCD | 已验证稳定 | 7 寸 `1024x600` EK79007 MIPI-DSI。当前使用直接 RGB565 framebuffer UI，不引入 LVGL。 |
| 触摸 | 已验证稳定 | GT911 电容触摸，坐标可在 UI 和串口中观察。 |
| 摄像头 | 已验证稳定 | SC2336 MIPI-CSI，预览已优化到约 30 FPS。 |
| 视觉 AI | 实验链路可用 | ESP-WHO 人脸检测可输出 `FACE/NOFACE` 和 bbox；表情识别仍在升级阶段。 |
| 音频/麦克风 | stub | I2S mic、codec、DAC 尚未接入实物。 |
| 舵机 | stub | LEDC PWM 控制路径预留，实物模块尚未到货。 |
| Wi-Fi/Cloud | 预留 | 网络任务已存在，HTTP/MQTT/API 尚未作为主线启用。 |

LCD bring-up 中已经处理过两个关键问题：`esp_lcd_panel_disp_on_off()` 对该面板返回 `ESP_ERR_NOT_SUPPORTED` 时不再崩溃；直接 framebuffer UI 下禁用 DMA2D，避免连续小块绘制导致显示频闪或 `previous draw operation is not finished`。

## 软件架构

`app_main()` 负责初始化 NVS、队列、事件组、底层 port driver，并启动 8 个 FreeRTOS 任务：

| 任务 | 主要职责 |
| --- | --- |
| `camera_task` | 初始化摄像头，采集帧，生成预览帧和视觉输入。 |
| `vision_ai_task` | 只处理最新视觉帧，执行人脸检测和表情识别，输出视觉结果。 |
| `audio_task` | 当前为音频 stub，周期性产生音量、唤醒、命令特征。 |
| `emotion_task` | 融合视觉、音频和交互频率，输出 `HAPPY/CALM/LONELY/ALERT/SLEEPY`。 |
| `dialogue_task` | 基于情绪状态产生本地规则回复，云端 AI 接口预留。 |
| `ui_task` | 负责 LCD framebuffer UI、触摸坐标、摄像头窗口和诊断信息刷新。 |
| `motion_task` | 当前为舵机 stub，后续接 LEDC PWM。 |
| `network_task` | Wi-Fi、HTTP/MQTT、云端 API 预留。 |

核心通信方式是队列和事件组。主要数据流如下：

```text
camera_task -> q_camera_frames / preview -> vision_ai_task -> q_vision_results
audio_task  -> q_audio_features ---------------------------> emotion_task
vision_ai_task + audio_task -------------------------------> emotion_task
emotion_task -> q_emotion_state -> ui_task / dialogue_task / motion_task
dialogue_task -> q_dialogue -> ui_task / audio_task / motion_task
```

关键事件包括 `APP_EVENT_WIFI_READY`、`APP_EVENT_CAMERA_READY`、`APP_EVENT_AUDIO_READY`、`APP_EVENT_UI_READY`、`APP_EVENT_AI_READY`。

## 主要目录说明

```text
main/
  main.c                         app_main、队列、事件组、任务创建
  echomate_app.h                 全局 app context 和任务入口声明
  echomate_types.h               统一消息、枚举和数据结构
  Kconfig.projbuild              EchoMate 功能开关
  idf_component.yml              ESP Registry 依赖
  tasks/                         8 个 FreeRTOS 任务
  drivers/                       LCD、camera、touch、audio、servo、wifi、imu port
  ai/                            vision、face detector、expression、emotion、wakeword
  ui/echomate_ui.c               直接 framebuffer UI
  models/README.md               ESP-DL 表情模型槽位说明
  compat/                        ESP-DL / ESP-IDF v6 兼容头文件
```

根目录中的关键配置文件：

- `sdkconfig.defaults`：稳定版默认配置。
- `sdkconfig.esp_who.defaults`：ESP-WHO 人脸检测实验配置。
- `sdkconfig.expression_dl.defaults`：ESP-DL 表情识别实验配置。
- `partitions_16mb.csv`：实验固件使用的 16MB 分区表。

## 构建、烧录与监视

首次进入 PowerShell 后建议先加载 ESP-IDF 环境：

```powershell
. D:\ESP-IDF\v6.0\esp-idf\export.ps1
idf.py set-target esp32p4
```

稳定版构建和烧录：

```powershell
idf.py build
idf.py -p COM3 flash monitor
```

ESP-WHO 人脸检测实验版使用独立 build 目录：

```powershell
idf.py -B build_esp_who_cfg "-DSDKCONFIG=build_esp_who_cfg/sdkconfig" "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.esp_who.defaults" build
idf.py -B build_esp_who_cfg -p COM3 flash monitor
```

ESP-DL 表情识别实验版使用独立 build 目录：

```powershell
idf.py -B build_expr_dl_cfg "-DSDKCONFIG=build_expr_dl_cfg/sdkconfig" "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.expression_dl.defaults" build
idf.py -B build_expr_dl_cfg -p COM3 flash monitor
```

常见启动标记：

```text
EchoMate booting on ESP32-P4
Firmware marker: ECHOMATE_LCD_DIAG_V2
EchoMate task framework started
```

如果 VS Code 烧录后现象异常，优先用上述命令行重新 `flash monitor`。实验固件使用 16MB 配置，回到稳定主线时建议重新烧录稳定版，确保分区和 app 镜像一致。

## 当前功能进度

- ESP-IDF / FreeRTOS 多任务框架已完成，8 个任务均能启动并通过队列形成闭环。
- LCD 显示稳定，EchoMate 主 UI 可显示 CAMERA、EMOTION、SYSTEM 三个区域。
- GT911 触摸稳定，触摸坐标可实时更新。
- SC2336 MIPI-CSI 摄像头预览稳定，当前目标为 30 FPS；最近优化后 `cvt_avg` 约 21-22 ms。
- ESP-WHO 人脸检测实验链路已跑通：无人脸时不误报，人脸出现后 `FACE` 可变为 `YES`，bbox 能跟随真人移动。
- 情绪引擎已闭环：视觉和 audio stub 可驱动 `HAPPY / CALM / ALERT / LONELY / SLEEPY` 状态变化。
- 表情识别目前仍以 heuristic/fallback 为主，已经加入 M/U/L 特征、确认帧、保持帧等稳定策略。
- ESP-DL 表情后端骨架已加入，支持模型槽位、初始化状态、fallback 和 ROI 样本日志。

## 视觉 AI 与表情识别状态

当前视觉链路分三层：

1. 人脸检测：稳定主线默认使用 heuristic；实验固件启用 ESP-WHO `HumanFaceDetect`。
2. 人脸过滤：ESP-WHO 结果会经过置信度、bbox 面积、宽高比、ROI 亮度/对比度过滤，降低误检。
3. 表情识别：当前 heuristic 可用于调试，但会受角度、光照、姿态影响；下一步目标是接入真正的 ESP-DL int8 表情分类模型。

ESP-DL 表情模型固定槽位：

```text
main/models/expression.espdl
```

第一版模型约定：

```text
输入: 96x96 RGB888 face crop
输出:
0: NEUTRAL
1: HAPPY
2: SAD
```

如果模型输入改为 GRAY8 或其他尺寸，需要同步修改 `sdkconfig.expression_dl.defaults` 和预处理代码。

`sdkconfig.expression_dl.defaults` 默认开启 `CONFIG_ECHOMATE_EXPRESSION_SAMPLE_LOG_ENABLE=y`。当有新的人脸检测结果时，串口会输出 `expr_sample` 日志，用于采集和分析表情样本。日志包含 bbox、M/U/L 指标、分类状态、可选 ESP-DL 分数，以及 8x8 亮度签名。

## UI / 串口诊断说明

CAMERA 区域常见字段：

- `FACE` / `NOFACE`：当前视觉结果是否有人脸。
- 后面的三位数字：人脸置信度或归一化分数。
- `Ixxx`：视觉推理耗时或最近一次推理计数/耗时显示，具体含义以当前 UI 字段实现为准。
- bbox：实验固件中可显示并跟随人脸移动。

EMOTION 区域常见字段：

- `FACE:YES/NO`：情绪模块接收到的人脸状态。
- `EXP:NEUTRAL/HAPPY/SAD/UNKNOWN`：表情结果。
- `CONF`：表情或情绪置信度。
- `M/U/L`：heuristic 表情特征，主要用于调试，不代表最终表情模型输出。

SYSTEM 区域常见字段：

- `LCD` / `TP` / `CAM`：显示、触摸、摄像头状态。
- `AI`：AI 后端总体状态。
- `REQ` / `ACT`：请求的视觉后端和实际启用的后端。
- `D/W/F`：camera/vision 诊断计数，常用于观察 dropped、written、fresh 等状态是否异常。
- `FPS` / `cvt_avg` / `cvt_max`：摄像头预览和转换性能。
- `DL:OFF`：ESP-DL 表情后端未启用。
- `DL:MISS`：启用了 ESP-DL，但没有找到 `main/models/expression.espdl`。
- `DL:OK`：模型已加载并作为 active expression backend 使用。
- `DL:FBACK`：ESP-DL 初始化或推理失败，已 fallback 到 heuristic。

串口重点关注：

- 是否出现 watchdog、panic、反复重启。
- AI 初始化是否在 UI 可见后进行。
- ESP-WHO 是否成功 active，失败时 fallback reason 是否明确。
- `expr_sample` 是否按预期输出，是否只在实验配置中启用。

## 已知限制与注意事项

- 当前还没有真正训练好的 `expression.espdl`，表情识别结果不要作为最终效果验收。
- Heuristic 表情算法对角度和光照敏感，已用于诊断，但不应继续只靠调阈值追求最终效果。
- 音频、麦克风、舵机硬件尚未到货，相关任务和 driver 仍是 stub。
- 当前 UI 为直接 framebuffer，不使用 LVGL；在 AI 接入稳定前不建议引入 LVGL，以免增加显示链路变量。
- 直接 framebuffer UI 下 DMA2D 保持禁用；若后续接 LVGL，可再交由 LVGL port 管理刷新和 DMA2D。
- ESP-WHO / ESP-DL 实验固件使用 16MB 分区配置，稳定版使用 2MB 单 app 配置。两者要用独立 build 目录，避免互相污染。
- 每次高风险 AI 改动后，先确认 LCD、触摸、摄像头预览和 ESP-WHO 人脸检测没有回退，再继续调模型。

## 下一步开发计划

1. 使用 `build_expr_dl_cfg` 实验固件采集更多 `expr_sample` 样本，覆盖中性、微笑、轻微低头、抬头、左右转头、不同光照。
2. 基于样本训练或准备轻量 int8 表情分类模型，并转换为 ESP-DL 可加载的 `expression.espdl`。
3. 将模型放入 `main/models/expression.espdl`，烧录 ESP-DL 表情实验版，确认 SYSTEM 显示 `DL:OK`。
4. 验证 `NEUTRAL / HAPPY / SAD` 在不同角度下的稳定性，记录推理耗时、置信度、fallback 情况。
5. 将真实表情结果接入现有情绪引擎，减少对 M/U/L heuristic 特征的依赖。
6. 音频模块到货后，进入 I2S microphone、speaker、wake word、command 识别 bring-up。
7. 舵机模块到货后，启用 LEDC PWM 实物控制，并先验证安全角度和限位。
8. 本地视觉和行为闭环稳定后，再推进 Wi-Fi、HTTP/MQTT、云端 AI 回复。

## 交接检查清单

- 稳定版 `idf.py build` 通过。
- 稳定版 `idf.py -p COM3 flash monitor` 后 LCD UI 正常显示。
- 触摸屏幕时 UI 坐标和串口日志更新。
- 摄像头预览稳定，FPS 接近 30，无黑屏、无 watchdog。
- ESP-WHO 实验版可构建、可烧录，人脸出现后 `FACE:YES` 且 bbox 跟随移动。
- ESP-DL 表情实验版在没有模型时仍可启动，并显示 `DL:MISS` 或明确 fallback，不影响 LCD/camera。
- 如果新增模型文件，确认路径为 `main/models/expression.espdl`，输出顺序仍是 `0: NEUTRAL, 1: HAPPY, 2: SAD`。
- 每次启用新硬件前，先记录实际模组、排线、供电、GPIO、I2C/I2S/LEDC 参数，再改 Kconfig 或 driver。
