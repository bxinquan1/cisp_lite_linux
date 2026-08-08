# CISP-Lite Linux

<p align="center">
  <b>CISP-Lite 在 Kria KV260 上的 Linux 相机软件栈</b><br/>
  V4L2 · libcamera · 树莓派 rpicam-apps · GStreamer
</p>

<p align="center">
  <a href="https://www.bilibili.com/video/BV1vjADzsEGn"><img src="https://img.shields.io/badge/Demo-Bilibili-00A1D6?style=flat-square&logo=bilibili&logoColor=white" alt="Bilibili Demo"/></a>
  <img src="https://img.shields.io/badge/Platform-KV260%20(ZynqMP)-E95420?style=flat-square" alt="Platform"/>
  <img src="https://img.shields.io/badge/Target-4K30FPS-2ea44f?style=flat-square" alt="Performance"/>
  <img src="https://img.shields.io/badge/libcamera-Raspberry%20Pi%20Compatible-c51a4a?style=flat-square" alt="libcamera"/>
</p>

---

## 目录

- [项目简介](#项目简介)
- [特性](#特性)
- [系统架构](#系统架构)
- [CISP-Lite IP](#cisp-lite-ip)
- [仓库结构](#仓库结构)
- [快速上手](#快速上手)
- [License](#license)

---

## 项目简介

**CISP-Lite** 是一套基于 **C++/HLS** 实现的轻量级图像信号处理器（ISP），面向 Xilinx 系 FPGA，支持运行时动态配置分辨率、Bayer 格式与各处理模块参数。设计目标最高 **4K@60FPS**，已在 **Kria KV260（xck26，类 ZynqMP 5EV）** 上验证 **4K@30FPS** 实时通路。

**CISP-Lite-Linux（本仓库）** 是面向该 ISP 的 **Linux 相机软件栈**，覆盖驱动、中间件到应用：

| 层级 | 内容 |
|------|------|
| 驱动层 | V4L2 / Media Controller：`cisp-lite`、`mipi-rx-to-video`、`ar1335`、`imx219` |
| 框架层 | 改造自树莓派的 **libcamera**（vc4 → `cisp_lite`）及 IPA |
| 应用层 | **rpicam-apps**、`cam`、**GStreamer**、Camera Tuning Tool（CTT） |
| 固件层 | PL bitstream / DTBO、预编译 rootfs 与 WIC 镜像脚本 |

目标是在自定义 FPGA ISP 上，复用树莓派成熟的相机软件生态与调参流程。

---

## 特性

本仓库定位为**软件栈**，核心在于生态兼容与工具链可迁移：

| 特性 | 说明 |
|------|------|
| **V4L2 / Media Controller** | 标准 Linux 视频接口；ISP / MIPI-RX / Sensor 接入 Media Graph，可用 `media-ctl`、`v4l2-ctl` 配置拓扑与抓流 |
| **libcamera** | 改造树莓派 vc4 pipeline 支持 `cisp_lite`，复用同一套 IPA、控制模型与 `cam` 工具 |
| **树莓派生态** | `rpicam-hello` / `rpicam-still` / `rpicam-vid` 及 CTT 用法与树莓派一致，应用与调参流程可直接迁移 |
| **GStreamer** | 支持 `libcamerasrc` 等标准插件，可组预览、编码、推流等 pipeline |
| **驱动与固件配套** | 含 PL bitstream / DTBO、双 Sensor（AR1335 / IMX219）驱动，支持 configfs 动态加载 |

---

## 系统架构

### Sensor → 应用端到端拓扑

双路 MIPI 将 Sensor RAW 经 FrameBuf Writer 写入 DDR；FrameBuf Reader 取帧送入 CISP-Lite；ISP 双通道 CVIP（CHN0 / CHN1）各经一路 FrameBuf Writer 写回 DDR，由 libcamera / rpicam / GStreamer 消费：

```mermaid
flowchart LR
  subgraph Sensors["Sensor"]
    AR1335
    IMX219
  end

  subgraph PL["Programmable Logic"]
    MIPI0["MIPI-RX<br/>(IAS1)"]
    MIPI1["MIPI-RX<br/>(RPi)"]
    WR0["FrameBuf<br/>Writer"]
    WR1["FrameBuf<br/>Writer"]
    RD["FrameBuf<br/>Reader"]
    ISP["CISP-Lite"]
    WR2["FrameBuf<br/>Writer<br/>(CHN0)"]
    WR3["FrameBuf<br/>Writer<br/>(CHN1)"]
  end

  subgraph PS["Processing System"]
    DDR[(DDR4)]
    APP["libcamera<br/>rpicam-apps<br/>GStreamer"]
  end

  AR1335 --> MIPI0 --> WR0 --> DDR
  IMX219 --> MIPI1 --> WR1 --> DDR
  DDR --> RD --> ISP
  ISP --> WR2 --> DDR
  ISP --> WR3 --> DDR
  DDR --> APP
```

| PL 模块 | 数量 | 说明 |
|---------|------|------|
| MIPI-RX | **2** | IAS1（AR1335）、RPi CSI（IMX219）各一路 |
| FrameBuf Writer | **4** | 两路 Sensor RAW + ISP 双通道（CHN0 / CHN1）各一路 |
| FrameBuf Reader | **1** | 从 DDR 读 RAW 送入 CISP-Lite |
| CISP-Lite | **1** | ISP 主处理核，双通道 CVIP 输出 |

### 硬件框图

基于 KV260：双 MIPI-RX 采集 → Frame Buffer 与 DDR 交互 → CISP-Lite 处理 → PS 侧软件栈消费。

![ZynqMP Hardware Diagram](doc/zynqmp_hw_diag.png)

| 分类 | 模块 | 说明 |
|------|------|------|
| 自定义 IP | MIPI-RX ×2、CISP-Lite | 采集与 ISP 处理核心 |
| Xilinx IP | FrameBuf Writer ×4、FrameBuf Reader ×1 | PL ↔ DDR 视频 DMA |
| Sensor | AR1335、IMX219 | IAS1 / RPi CSI |
| PS 外设 | DDR4、SD、ETH、DP/HDMI | 存储、网络与显示 |

### 软件栈框图

自下而上：硬件 IP → V4L2 驱动 → libcamera → 树莓派系应用与 GStreamer。

![Camera Software Diagram](doc/camera_sw_diag.png)

| 图例 | 含义 |
|------|------|
| 黄色 | 本项目新增（驱动 / IP） |
| 绿色 | 本项目修改（libcamera 等，对接树莓派生态） |
| 棕色 | Xilinx 既有视频 IP / 驱动 |

### 软件组件版本

| 组件 | 版本 / 基线 | 说明 |
|------|-------------|------|
| Linux | linux-xlnx **xilinx-v2022.1** | 含 BSP 驱动链接与补丁 |
| libcamera | **0.6.0-rpt20251202** | 树莓派系，适配 `cisp_lite` |
| rpicam-apps | **1.11.0** | 与上述 libcamera 配套 |
| 平台 | Kria **KV260** | Zynq UltraScale+ MPSoC |

### Sensor 支持

| Sensor | 接口 | 典型分辨率 | 说明 |
|--------|------|------------|------|
| AR1335 | IAS1 | 3840×2160 @10bit | 默认演示路径 |
| IMX219 | RPi CSI | 3280×2464 @10bit | 可选第二路 |

---

## CISP-Lite IP

使用 C++/HLS 描述，可综合到 Xilinx FPGA。支持软件动态配置分辨率、Bayer 格式与各模块参数；片上提供 AE / AWB 统计，供 libcamera IPA 做 3A 闭环。

### 处理流水线

![CISP-Lite Diagram](doc/cisp_lite_diag.png)

```text
Bayer RAW
  │
  ▼
 DPC → BLC → BNR → DGAIN → LSC ──► STAT_AE
                           │
                           ▼
                      DEMOSAIC ──► STAT_AWB
                           │
                           ▼
                  WB → CCM → GAMMA → CSC
                           │
                           ▼
                    YNR / CNR → EE
                           │
              ┌────────────┴────────────┐
              ▼                         ▼
         CVIP CHN0                 CVIP CHN1
   YUV2RGB→CROP→DSCALE→444TO422   （同左，独立配置）
```

### 模块说明

<details>
<summary><b>CISP 主通路（点击展开）</b></summary>

| 模块 | 名称 | 功能简述 |
|------|------|----------|
| `cisp_dpc` | 坏点校正 | 5×5 邻域内 8 个邻近像素均大于/小于当前像素时，以中值替换 |
| `cisp_blc` | 黑电平校正 | RGGB 四通道分别减去配置的黑电平 |
| `cisp_bnr` | 拜耳降噪 | 简化双边滤波 |
| `cisp_dgain` | 数字增益 | 像素乘以配置增益 |
| `cisp_lsc` | 镜头阴影校正 | Mesh 网格 16×12，四通道增益表 |
| `cisp_demosaic` | 去马赛克 | 基于边缘、色度与色差的自适应插值 |
| `cisp_wb` | 白平衡 | RGB 三通道乘增益 |
| `cisp_ccm` | 色彩校正矩阵 | 3×3 CCM |
| `cisp_gamma` | Gamma | 查表 Gamma |
| `cisp_csc` | 色彩空间转换 | 整数优化 RGB→YUV |
| `cisp_ynr` | Y 降噪 | 7×7 双边滤波 |
| `cisp_cnr` | UV 降噪 | 可选高斯滤波 |
| `cisp_ee` | 边缘增强 | Y 通道高频增强 |
| `cisp_stat_ae` | AE 统计 | 指定 ROI 四通道像素数/和及直方图 |
| `cisp_stat_awb` | AWB 统计 | 指定 ROI 且落在阈值范围内的 RGB 统计 |

</details>

<details>
<summary><b>CVIP 后处理通路（点击展开）</b></summary>

| 模块 | 名称 | 功能简述 |
|------|------|----------|
| `cvip_yuv2rgb` | YUV→RGB | 整数优化转换 |
| `cvip_crop` | 裁剪 | 可配置 ROI |
| `cvip_dscale` | 缩小 | 宽/高分别支持 1/N |
| `cvip_yuv444to422` | 444→422 | 作为 `v_frmbuf_wr` 源写入内存（NV12）；axis_422 与 axis_420 时序相同 |

双通道 CVIP（CHN0 / CHN1）可独立配置，典型用途：一路全分辨率、一路缩略预览或编码输入。

</details>

---

## 仓库结构

```text
cisp_lite_linux-master/
├── README.md
├── LICENSE
├── debug_cmd.txt              # 进阶调试命令参考
├── doc/                       # 架构图、演示截图、drawio 源文件
│   ├── cisp_lite_diag.png
│   ├── zynqmp_hw_diag.png
│   ├── camera_sw_diag.png
│   ├── demo.png
│   └── diagrams.drawio
├── bsp/
│   ├── drivers/
│   │   ├── cisp_lite/         # cisp-lite / mipi-rx / ar1335 等
│   │   └── allegro/           # VCU 编解码相关驱动
│   ├── fpga/                  # bitstream、DTSI、DTBO 构建
│   ├── patch/                 # linux-xlnx 补丁
│   ├── build_arm64.sh         # 内核 + 驱动 + FPGA 构建
│   └── install_arm64.sh       # 产物安装（如 TFTP rootfs）
├── linux-xlnx-xilinx-v2022.1/ # Xilinx Linux 内核树
├── libcamera-0.6.0-rpt20251202/  # 适配 cisp-lite 的 libcamera
├── rpicam-apps-1.11.0/        # 树莓派 rpicam 应用集
└── prebuild/                  # 预编译 boot / rootfs / mkwic.sh
```

---

## 快速上手

### 硬件准备

| 项目 | 要求 |
|------|------|
| 开发板 | AMD/Xilinx **Kria KV260** |
| Sensor | **AR1335** 接在 **IAS1**（IMX219 可选，接 RPi CSI） |
| 存储 | ≥ **8GB** microSD |
| 显示 | HDMI / DP 显示器 |
| 调试 | 串口（115200） |

### 烧写与运行

1. 下载 [kv260_cisp_lite.wic.zip](https://pan.baidu.com/s/1z74ih8WoCCyACkisCaqyvg?pwd=9evw) 镜像，用 [balenaEtcher](https://etcher.balena.io/) 烧写到 SD 卡  
2. 插入 SD 卡，接好 Sensor、串口与显示器，上电启动  
3. 系统就绪后执行：

```bash
./load_drv.sh
modetest -D fd4a0000.display -w 40:alpha:0
rpicam-hello -t 0
```

`load_drv.sh` 会通过 configfs 加载 PL（DTBO + bitstream）并插入相关内核模块。之后与树莓派相同，一条 `rpicam-hello` 即可实时预览。

### 演示视频

[![视频演示](doc/demo.png)](https://www.bilibili.com/video/BV1vjADzsEGn)

更多进阶命令（Media Graph、抓流、GStreamer 等）见 [`debug_cmd.txt`](debug_cmd.txt)；架构图源文件见 [`doc/diagrams.drawio`](doc/diagrams.drawio)。

---

## License

Copyright (c) 2026 bxinquan

第三方组件（Linux、libcamera、rpicam-apps、Allegro VCU 等）遵循各自原有许可证。
