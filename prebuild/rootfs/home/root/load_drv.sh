#!/bin/sh

# load ko
mkdir -p /configfs
mount -t configfs configfs /configfs
echo 0 > /sys/class/fpga_manager/fpga0/flags
mkdir /configfs/device-tree/overlays/full
echo -n "cisp_lite_kv260_pl.dtbo" > /configfs/device-tree/overlays/full/path
insmod /lib/modules/cisp-lite.ko
insmod /lib/modules/mipi-rx-to-video.ko
insmod /lib/modules/dw9790a-vcm.ko
insmod /lib/modules/ar1335.ko
insmod /lib/modules/imx219.ko
insmod /lib/modules/dmaproxy.ko
insmod /lib/modules/allegro.ko
insmod /lib/modules/al5e.ko
insmod /lib/modules/al5d.ko

# ar1335 vcm
# i2ctransfer -y 5 w2@0x0c 0x02 0x00
# i2ctransfer -y 5 w3@0x0c 0x00 0x2d 0x00  # code<<6
