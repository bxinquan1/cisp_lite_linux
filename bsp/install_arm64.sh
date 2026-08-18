#!/bin/sh

PREBUILD=../prebuild

cd ../linux-xlnx-xilinx-v2022.1
cp arch/arm64/boot/Image $PREBUILD/boot/
cp arch/arm64/boot/dts/xilinx/smk-k26-revA-sck-kv-g-revB.dtb $PREBUILD/boot/system.dtb

cd -
cp fpga/cisp_lite_kv260_pl.dtbo fpga/cisp_lite_kv260_wrapper.bit.bin $PREBUILD/rootfs/lib/firmware/
cp `find drivers -name '*.ko'` $PREBUILD/rootfs/lib/modules/

