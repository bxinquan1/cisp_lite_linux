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
    ./load_drv.sh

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

### 测试isp-pipeline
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

#### 单显示 (1080 YUY2)
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:UYVY8_1X16/1920x1080 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:UYVY8_1X16/1920x1080 field:none]'
    gst-launch-1.0 libcamerasrc camera-name=/base/axi/i2c@a0000000/i2c_switcher@74/i2c@1/camera@36 \
      ! video/x-raw,format=YUY2,width=1920,height=1080 \
      ! kmssink bus-id=fd4a0000.display fullscreen-overlay=1 async=false

#### 单录制 (4K NV12 -> H.264)
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:VYYUYY8_1X24/3840x2160 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:VYYUYY8_1X24/3840x2160 field:none]'
    gst-launch-1.0 -e libcamerasrc camera-name=/base/axi/i2c@a0000000/i2c_switcher@74/i2c@1/camera@36 \
      ! video/x-raw,format=NV12,width=3840,height=2160 \
      ! omxh264enc target-bitrate=25000 max-bitrate=30000 control-rate=variable \
          entropy-mode=1 gop-mode=basic gop-length=26 periodicity-idr=52 \
          prefetch-buffer=true qp-mode=auto min-qp=16 max-qp=40 \
      ! video/x-h264,profile=high,level=\(string\)5.1 \
      ! h264parse config-interval=-1 ! mpegtsmux \
      ! filesink location=rec_4k.ts

    1080 录像：
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:VYYUYY8_1X24/1920x1080 field:none]'
    gst-launch-1.0 -e libcamerasrc camera-name=/base/axi/i2c@a0000000/i2c_switcher@74/i2c@1/camera@36 \
      ! video/x-raw,format=NV12,width=1920,height=1080 \
      ! omxh264enc target-bitrate=8000 max-bitrate=10000 control-rate=variable \
          entropy-mode=1 gop-mode=basic gop-length=30 periodicity-idr=60 \
          prefetch-buffer=true qp-mode=auto min-qp=16 max-qp=40 \
      ! video/x-h264,profile=high,level=\(string\)4.1 \
      ! h264parse config-interval=-1 ! mpegtsmux \
      ! filesink location=rec_1080.ts

#### 显示 + 录制 (4K NV12 录像 + 1080 YUY2 预览)
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":1[fmt:VYYUYY8_1X24/3840x2160 field:none]'
    media-ctl -d /dev/media0 --set-v4l2 '"b0020000.cisp_lite":2[fmt:UYVY8_1X16/1920x1080 field:none]'
    gst-launch-1.0 -e libcamerasrc name=cam camera-name=/base/axi/i2c@a0000000/i2c_switcher@74/i2c@1/camera@36 \
      ! video/x-raw,format=NV12,width=3840,height=2160 ! queue max-size-buffers=4 \
      ! omxh264enc target-bitrate=25000 max-bitrate=30000 control-rate=variable \
          entropy-mode=1 gop-mode=basic gop-length=26 periodicity-idr=52 \
          prefetch-buffer=true qp-mode=auto min-qp=16 max-qp=40 \
      ! video/x-h264,profile=high,level=\(string\)5.1 \
      ! h264parse config-interval=-1 ! mpegtsmux \
      ! filesink location=rec_4k.ts \
      cam.src_0 ! video/x-raw,format=YUY2,width=1920,height=1080 \
      ! queue max-size-buffers=2 leaky=downstream \
      ! kmssink bus-id=fd4a0000.display fullscreen-overlay=1 async=false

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
    gst-launch-1.0 libcamerasrc camera-name="/base/axi/i2c@a0000000/i2c_switcher@74/i2c@2/camera@10" \
      ! video/x-raw,format=NV12,width=1920,height=1080 \
      ! omxh264enc target-bitrate=8000 max-bitrate=10000 control-rate=variable \
          entropy-mode=1 gop-mode=basic gop-length=30 periodicity-idr=60 \
          prefetch-buffer=true qp-mode=auto min-qp=16 max-qp=40 \
      ! video/x-h264,profile=high,level=\(string\)4.1 \
      ! h264parse config-interval=-1 ! mpegtsmux ! filesink location=test.mp4


## TODO
