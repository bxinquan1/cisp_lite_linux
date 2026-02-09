# 项目简介
    CISP-Lite是基于C++/HLS实现的轻量级图像信号处理器ISP,设计最高支持4K60FPS,在KV260(xck26,类zynqmp5ev)上已实现4K30FPS
    CISP-Lite-Linux是为了在linux系统上支持CISP-Lite的软件栈,包括驱动(v4l2),中间件(libcamera),应用层(rpicam-apps,ctt,gstreamer)

# CISP-Lite
    使用C++/HLS语言设计,支持Xilinx系统FPGA,支持软件动态配置分辨率,Bayer格式,图像处理模块参数等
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
    驱动层
        cisp-lite : CISP-Lite IP驱动
        mipi-rx-to-video : MipiRX IP驱动
        ar1335 : AR1335 CMOS Sensor驱动
    libcamera
        开源Linux/Android相机软件栈, 目前支持树莓派,Mali-C55,rk,nxp等平台
        此版本是基于树莓派vc4平台魔改支持cisp-lite, 这样树莓派系统camera软件均可用于cisp-lite
        CTT是树莓派camera-tuning-tool, 同样适用于cisp-lite, 但由于部分处理算法不同, 部分特性不被支持
        包括cam,rpicam-apps,gstreamer等工具适用于cisp-lite
    rpicam-apps
        树莓派camera工具集,由于该工具集基于libcamera实现,固同样适用于本平台

![Camera Software Diagram](doc/camera_sw_diag.png)

# 调试命令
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
    insmod /lib/modules/tca9546a.ko
    insmod /lib/modules/ar1335.ko
    insmod /lib/modules/mipi-rx-to-video.ko
    insmod /lib/modules/cisp-lite.ko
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
    echo 0xf > /sys/class/video4linux/v4l-subdev0/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev1/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev2/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev3/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev4/dev_debug
    echo 0xf > /sys/class/video4linux/v4l-subdev5/dev_debug
    echo 1 > /sys/module/videobuf2_v4l2/parameters/debug


## 测试sensor/mipirx
    media-ctl --device /dev/media0 --print-topology
    media-ctl --set-v4l2 '"ar1335 3-0036":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl --set-v4l2 '"a0020000.mipi_rx_to_video":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl --set-v4l2 '"a0020000.mipi_rx_to_video":1[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl --set-v4l2 '"axi:camif_ias1_axis_subsetconv":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl --set-v4l2 '"axi:camif_ias1_axis_subsetconv":1[fmt:Y10_1X10/3840x2160]'
    
    v4l2-ctl -d /dev/video0 -l
    v4l2-ctl -d /dev/video0 -c exposure=3000,analogue_gain=0x2020
    v4l2-ctl -d /dev/video0 -C exposure,analogue_gain
    v4l2-ctl -d /dev/video0 --set-fmt-video=width=3840,height=2160,pixelformat=XY10,bytesperline=5120 --stream-mmap=3 --stream-skip=30 --stream-count=60 --stream-poll --stream-to=camera.raw10

## 测试isp-pipeline
    media-ctl -d /dev/media1 --print-topology
    media-ctl -d /dev/media1 --set-v4l2 '"b0010000.cisp_lite":0[fmt:SGRBG10_1X10/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"b0010000.cisp_lite":1[fmt:UYVY8_1X16/3840x2160 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"b0010000.cisp_lite":2[fmt:UYVY8_1X16/3840x2160 field:none]'
    v4l2-ctl -d /dev/video1 -c low_latency_controls=2
    v4l2-ctl -d /dev/video2 -c low_latency_controls=2
    v4l2-ctl -d /dev/video3 -c low_latency_controls=2
    
    v4l2-ctl -d /dev/video4 --set-fmt-meta CISP --stream-mmap=3 --stream-poll --stream-loop --stream-to=camera.stat &
    v4l2-ctl -d /dev/video1 --set-fmt-video=width=3840,height=2160,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera1.yuyv &
    v4l2-ctl -d /dev/video2 --set-fmt-video=width=3840,height=2160,pixelformat=YUYV --stream-mmap=3 --stream-poll --stream-to=camera2.yuyv &
    v4l2-ctl -d /dev/video3 --set-fmt-video-out=width=3840,height=2160,pixelformat=XY10,bytesperline=5120 --stream-out-mmap=3 --stream-poll --stream-from=camera.raw10

## 测试libcamera
    export LIBCAMERA_IPA_MODULE_PATH=/usr/lib/libcamera
    export LIBCAMERA_IPA_PROXY_PATH=/usr/libexec/libcamera
    export LIBCAMERA_IPA_CONFIG_PATH=/usr/share/libcamera/ipa
    export LIBCAMERA_LOG_LEVELS=*:INFO
    cam -l
    cam -c 1 -s width=3840,height=2160,pixelformat=YUYV,role=video,colorspace=rec709 --capture=10 --file

## 测试rpicam-apps
    modetest -D fd4a0000.display -w 40:alpha:0
    rpicam-hello -t 0 
    rpicam-hello -t 0 --viewfinder-mode 3840:2160:10:P
    rpicam-still --mode 3840:2160:10:P --width 1920 --height 1080 -r -o image.jpg
    rpicam-still --mode 1920:1080:10:P --width 1920 --height 1080 -r -o image.jpg

## 测试gstreamer
    media-ctl -d /dev/media1 --set-v4l2 '"b0010000.cisp_lite":1[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    media-ctl -d /dev/media1 --set-v4l2 '"b0010000.cisp_lite":2[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    gst-launch-1.0 libcamerasrc camera-name="/base/axi/i2c@a0000000/camera@36" ! video/x-raw,format=NV12,width=1920,height=1080 ! omxh264enc target-bitrate=4000 ! h264parse config-interval=-1 ! mpegtsmux ! filesink location=test.mp4


## TODO
    格式自动配置bug (先配vyyuyy，直接rpicam-hello会报错)
    libcamera关于格式转换代码还需通用化
