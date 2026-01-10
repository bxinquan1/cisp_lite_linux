#!/bin/sh

cd ../linux-xlnx-xilinx-v2022.1
cp arch/arm64/boot/Image /tftpboot/zynqmp/
cp arch/arm64/boot/dts/xilinx/smk-k26-revA-sck-kv-g-revB.dtb /tftpboot/zynqmp/system.dtb

cd -
cp fpga/cisp_lite_kv260_pl.dtbo fpga/cisp_lite_kv260_wrapper.bit.bin /tftpboot/zynqmp/rootfs/lib/firmware/
cp `find drivers -name '*.ko'` /tftpboot/zynqmp/rootfs/lib/modules/

