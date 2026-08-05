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
- 此版本是基于树莓派vc4平台魔改支持cisp-lite, 这样树莓派系统camera软件均可用于cisp-lite
- CTT是树莓派camera-tuning-tool, 同样适用于cisp-lite, 但由于部分处理算法不同, 部分特性不被支持
- 包括cam,rpicam-apps,gstreamer等工具适用于cisp-lite
3. rpicam-apps:
- 树莓派camera工具集,由于该工具集基于libcamera实现,固同样适用于本平台

![Camera Software Diagram](doc/camera_sw_diag.png)

# 调试命令

## 硬件环境
1. 连接调试串口
2. AR1335接在IAS1接口上
3. IMX219接在RPI接口上
4. 连接以太网到局域网内
5. 连接HDMI显示器

## 软件环境
1. ubuntu安装tftp和nfs-kernel服务
2. kv260的uboot需支持eth，且能访问ubuntu的nfs和tftp服务
3. 拷贝prebuild/*到/tftpboot/zynqmp/目录下

## u-boot启动linux环境
    gpio clear 38
    gpio set 38
    setenv bootargs 'earlycon console=ttyPS1,115200 clk_ignore_unused root=/dev/nfs rw nfsroot=192.168.1.10:/tftpboot/zynqmp/rootfs,nolock,nfsvers=3 ip=192.168.137.123:192.168.1.10:192.168.137.1:255.255.255.0:target:eth0:off cma=1000M '
    setenv ipaddr 192.168.137.123; setenv netmask 255.255.255.0; setenv gatewayip 192.168.137.1; setenv serverip 192.168.1.10
    tftpboot 0x00200000 zynqmp/Image; tftpboot 0x00100000 zynqmp/system.dtb
    booti 0x00200000 - 0x00100000


## linux-读写物理地址
    devmem 0xFF180180 32

## 动态加载dtbo+bitstream+driver
    mkdir -p /configfs
    mount -t configfs configfs /configfs
    echo 0 > /sys/class/fpga_manager/fpga0/flags
    mkdir /configfs/device-tree/overlays/full
    echo -n "cisp_lite_kv260_pl.dtbo" > /configfs/device-tree/overlays/full/path
    insmod /lib/modules/cisp-lite.ko
    insmod /lib/modules/mipi-rx-to-video.ko
    insmod /lib/modules/ar1335.ko
    insmod /lib/modules/imx219.ko
    insmod /lib/modules/dmaproxy.ko
    insmod /lib/modules/allegro.ko
    insmod /lib/modules/al5e.ko
    insmod /lib/modules/al5d.ko

## 动态卸载dtbo+bitstream
    rmdir /configfs/device-tree/overlays/full

## enable debug
    echo 0xf > /sys/class/video4linux/video0/dev_debug
    echo 0xf > /sys/class/video4linux/video1/dev_debug
    echo 0xf > /sys/class/video4linux/video2/dev_debug
    echo 0xf > /sys/class/video4linux/video3/dev_debug
    echo 0xf > /sys/class/video4linux/video4/dev_debug
    echo 0xf > /sys/class/video4linux/video5/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev0/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev1/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev2/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev3/dev_debug
    echo 1 > /sys/module/videobuf2_v4l2/parameters/debug

## 测试ar1335,接在IAS1接口

### 设备vcm焦距
    i2ctransfer -y 5 w2@0x0c 0x02 0x00
    i2ctransfer -y 5 w3@0x0c 0x00 0x2d 0x00  # code<<6

### 测试mipirx
    media-ctl -d /dev/media1 --print-topology
    media-ctl -d /dev/media1 --set-v4l2 '"ar1335 5-0036":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"a0020000.mipi_rx_to_video":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"a0020000.mipi_rx_to_video":1[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"axi:camif_ias1_axis_subsetconv":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"axi:camif_ias1_axis_subsetconv":1[fmt:SGRBG10_1X10/3840x2160]'
    v4l2-ctl -d /dev/video0 -l
    v4l2-ctl -d /dev/video0 -c exposure=3000,analogue_gain=0x2020
    v4l2-ctl -d /dev/video0 -C exposure,analogue_gain
    v4l2-ctl -d /dev/video0 --set-fmt-video=width=3840,height=2160,pixelformat=BA10,bytesperline=5120 --stream-mmap=3 --stream-skip=30 --stream-count=10 --stream-poll --stream-to=camera.raw10

### isp-pipeline
    media-ctl -d /dev/media0 --print-topology
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:UYVY8_1X16/3840x2160 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:UYVY8_1X16/3840x2160 field:none]'
    v4l2-ctl -d /dev/video2 -c low_latency_controls=2
    v4l2-ctl -d /dev/video3 -c low_latency_controls=2
    v4l2-ctl -d /dev/video4 -c low_latency_controls=2
    v4l2-ctl -d /dev/video5 --set-fmt-meta CISP --stream-mmap=3 --stream-poll --stream-loop --stream-to=camera.stat &
    v4l2-ctl -d /dev/video2 --set-fmt-video=width=3840,height=2160,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera1.yuyv &
    v4l2-ctl -d /dev/video3 --set-fmt-video=width=3840,height=2160,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera2.yuyv &
    v4l2-ctl -d /dev/video4 --set-fmt-video-out=width=3840,height=2160,pixelformat=BA10,bytesperline=5120 --stream-out-mmap=1 --stream-poll --stream-from=camera.raw10

### 测试libcamera
    export LIBCAMERA_IPA_MODULE_PATH=/usr/lib/libcamera
    export LIBCAMERA_IPA_PROXY_PATH=/usr/libexec/libcamera
    export LIBCAMERA_IPA_CONFIG_PATH=/usr/share/libcamera/ipa
    export LIBCAMERA_LOG_LEVELS=*:INFO
    cam -l
    cam -c 1 -s width=3840,height=2160,pixelformat=YUYV,role=video,colorspace=rec709 --capture=10 --file

### 测试rpicam-apps
    modetest -D fd4a0000.display -w 40:alpha:0
    rpicam-hello -t 0 
    rpicam-hello -t 0 --viewfinder-mode 3840:2160:10:P
    rpicam-still --mode 3840:2160:10:P --width 1920 --height 1080 -r -o image.jpg
    rpicam-still --mode 1920:1080:10:P --width 1920 --height 1080 -r -o image.jpg

### 测试gstreamer
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    gst-launch-1.0 libcamerasrc camera-name="/base/axi/i2c@a0000000/i2c_switcher@74/i2c@1/camera@36" ! video/x-raw,format=NV12,width=1920,height=1080 ! omxh264enc target-bitrate=4000 ! h264parse config-interval=-1 ! mpegtsmux ! filesink location=test.mp4

## 测试imx219,接在RPI接口

### 测试mipirx
    media-ctl -d /dev/media2 --print-topology
    media-ctl -d /dev/media2 --set-v4l2 '"imx219 6-0010":0[fmt:SRGGB10_1X10/3280x2464 field:none]'
    media-ctl -d /dev/media2 --set-v4l2 '"a0030000.mipi_rx_to_video":0[fmt:SRGGB10_1X10/3280x2464 field:none]'
    media-ctl -d /dev/media2 --set-v4l2 '"a0030000.mipi_rx_to_video":1[fmt:SRGGB10_1X10/3280x2464 field:none]'
    media-ctl -d /dev/media2 --set-v4l2 '"axi:camif_rpi_axis_subsetconv":0[fmt:SRGGB10_1X10/3280x2464 field:none]'
    media-ctl -d /dev/media2 --set-v4l2 '"axi:camif_rpi_axis_subsetconv":1[fmt:SRGGB10_1X10/3280x2464]'
    v4l2-ctl -d /dev/video1 -l
    v4l2-ctl -d /dev/video1 -c exposure=2000,analogue_gain=10
    v4l2-ctl -d /dev/video1 -C exposure,analogue_gain
    v4l2-ctl -d /dev/video1 --set-fmt-video=width=3280,height=2464,pixelformat=RG10,bytesperline=5120 --stream-mmap=3 --stream-skip=30 --stream-count=10 --stream-poll --stream-to=camera.raw10

### isp-pipeline
    media-ctl -d /dev/media0 --print-topology
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":0[fmt:SRGGB10_1X10/3280x2464 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:UYVY8_1X16/3280x2464 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:UYVY8_1X16/3280x2464 field:none]'
    v4l2-ctl -d /dev/video2 -c low_latency_controls=2
    v4l2-ctl -d /dev/video3 -c low_latency_controls=2
    v4l2-ctl -d /dev/video4 -c low_latency_controls=2
    v4l2-ctl -d /dev/video5 --set-fmt-meta CISP --stream-mmap=3 --stream-poll --stream-loop --stream-to=camera.stat &
    v4l2-ctl -d /dev/video2 --set-fmt-video=width=3280,height=2464,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera1.yuyv &
    v4l2-ctl -d /dev/video3 --set-fmt-video=width=3280,height=2464,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera2.yuyv &
    v4l2-ctl -d /dev/video4 --set-fmt-video-out=width=3280,height=2464,pixelformat=RG10,bytesperline=5120 --stream-out-mmap=1 --stream-poll --stream-from=camera.raw10

### 测试libcamera
    export LIBCAMERA_IPA_MODULE_PATH=/usr/lib/libcamera
    export LIBCAMERA_IPA_PROXY_PATH=/usr/libexec/libcamera
    export LIBCAMERA_IPA_CONFIG_PATH=/usr/share/libcamera/ipa
    export LIBCAMERA_LOG_LEVELS=*:INFO
    cam -l
    cam -c 1 -s width=3280,height=2464,pixelformat=YUYV,role=video,colorspace=rec709 --capture=10 --file

### 测试rpicam-apps
    modetest -D fd4a0000.display -w 40:alpha:0
    rpicam-hello -t 0 --vflip --viewfinder-width 1920 --viewfinder-height 1080
    rpicam-hello -t 0 --vflip --viewfinder-mode 3280:2464:10:P --viewfinder-width 1920 --viewfinder-height 1080
    rpicam-still --viewfinder-width 1920 --viewfinder-height 1080 --mode 1920:1080:10:P --width 1920 --height 1080 -r -o image.jpg

### 测试gstreamer
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    gst-launch-1.0 libcamerasrc camera-name="/base/axi/i2c@a0000000/i2c_switcher@74/i2c@2/camera@10" ! video/x-raw,format=NV12,width=1920,height=1080 ! omxh264enc target-bitrate=4000 ! h264parse config-interval=-1 ! mpegtsmux ! filesink location=test.mp4


## TODO
    格式自动配置bug (先配vyyuyy，直接rpicam-hello会报错)

[![视频演示](doc/demo.png)](https://www.bilibili.com/video/BV1vjADzsEGn)
