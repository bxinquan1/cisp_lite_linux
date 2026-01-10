#!/bin/sh

cd ../linux-xlnx-xilinx-v2022.1

if ! [ -s drivers/staging/cisp_lite ]; then
	ln -s ../../../bsp/drivers/cisp_lite drivers/staging/cisp_lite
fi

if ! [ -s drivers/staging/allegro ]; then
	ln -s ../../../bsp/drivers/allegro drivers/staging/allegro
fi

git apply ../bsp/patch/linux-xlnx-xilinx-v2022.1.patch
ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- make xilinx_zynqmp_defconfig
ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- make -j8

cd ../bsp/fpga; make


