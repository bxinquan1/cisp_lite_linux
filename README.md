# 项目简介

CISP-Lite是基于C++/HLS实现的轻量级图像信号处理器ISP,设计最高支持4K60FPS,在KV260(xck26,类zynqmp5ev)上已实现4K30FPS

CISP-Lite-Linux是为了在linux系统上支持CISP-Lite的软件栈,包括驱动(v4l2),中间件(libcamera),应用层(rpicam-apps,ctt,gstreamer)

# CISP-Lite
使用C++/HLS语言设计,支持Xilinx系统FPGA,支持软件动态配置分辨率,Bayer格式,图像处理模块参数等

    cisp_dpc      - 坏点校正 (5x5领域内8个临近像素均大于或小于当前像素使用中值替换)
    cisp_blc      - 黑电平校正 (RGGB四通道分别减去配置好的黑电平值)
    cisp_bnr      - 拜耳降噪 (简化版双边滤波降噪)
    cisp_dgain    - 数字增益 (直接乘以配置好增益值)
    cisp_lsc      - 镜头阴影校正 (Mesh网格16x12四通道增益表)
    cisp_demosaic - 去马赛克 (基于边缘、色度和色差自适应插值)
    cisp_wb       - 白平衡增益 (RGB三通道乘以配置的增益值)
    cisp_ccm      - 色彩校正矩阵 (RGB三通道乘以配置的3x3矩阵)
    cisp_gamma    - Gamma校正 (RGB三通道基于查表的Gamma校正)
    cisp_csc      - 色彩空间转换 (基于整数优化的RGB2YUV转换公式)
    cisp_ynr      - Y通道降噪 (7x7双边滤波降噪)
    cisp_cnr      - UV通道降噪 (可选择的高斯滤波器)
    cisp_ee       - Y通道边缘增强 (对高频图像信号增强)
    cisp_stat_ae  - 自动曝光统计 (统计指定区域内4通道像素数,像素值和及直方图)
    cisp_stat_awb - 自动白平衡统计 (统计指定区域内且像素值在指定范围内的3通道像素数,像素值和)
    cvip_yuv2rgb     - YUV2RGB色彩空间转换 (基于整数优化的转换公式)
    cvip_crop        - 图像裁剪 (可配置裁剪区域)
    cvip_dscale      - 图像缩小 (宽高分别支持1/N倍缩小)
    cvip_yuv444to422 - YUV444转422（做为v_frmbuf_wr源写到内存NV12,axis_422与axis_420时序相同）
    -> DPC -> BLC -> BNR -> DGAIN -> LSC -> DEMOSAIC -> WB -> CCM -> GAMMA -> CSC -> YNR/CNR -> EE -> YUV2RGB -> CROP -> DSCALE -> 444TO422 ->
                                         |           |                                             |
                                         v           v                                             |
                                       STAT_AE   STAT_AWB                                          -> YUV2RGB -> CROP -> DSCALE -> 444TO422 ->

![CISP-Lite Diagram](doc/cisp_lite_diag.png)

# CISP-Lite-FPGA
基于Kria KV260开发板设计实现的ISP演示硬件系统,使用了mipi-rx,cisp-lite IP核

![ZynqMP Hardware Diagram](doc/zynqmp_hw_diag.png)

# CISP-Lite-Linux
CISP-Lite在Linux上的相机软件栈
1. 驱动层:
- cisp-lite : CISP-Lite IP驱动
- mipi-rx-to-video : MipiRX IP驱动
- ar1335 : AR1335 CMOS Sensor驱动
2. libcamera:
- 开源Linux/Android相机软件栈, 目前支持树莓派,Mali-C55,rk,nxp等平台
- 此版本是修改树莓派vc4相关代码支持cisp-lite, 这样树莓派系统camera软件均可用于cisp-lite
- CTT是树莓派camera-tuning-tool, 同样适用于cisp-lite, 但由于部分处理算法不同, 部分特性不被支持
- 包括cam,rpicam-apps,gstreamer等工具适用于cisp-lite
3. rpicam-apps:
- 树莓派camera工具集,由于该工具集基于libcamera实现,固同样适用于本平台

![Camera Software Diagram](doc/camera_sw_diag.png)

# 快速上手
1. 下载[kv260_cisp_lite.wic.zip]()镜像文件,使用balenaEtcher工具烧写到sd卡(不少于8GB)
2. kv260主板插入sd卡,AR1335接在IAS1接口上,连接调试串口,HDMI显示器
3. 连接电源启动,待系统启动完成后执行
    ./load_drv.sh
    modetest -D fd4a0000.display -w 40:alpha:0
    rpicam-hello -t 0

[![视频演示](doc/demo.png)](https://www.bilibili.com/video/BV1vjADzsEGn)
