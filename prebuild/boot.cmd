fatload mmc 1:1 0x00200000 Image
fatload mmc 1:1 0x00100000 system.dtb
setenv bootargs 'earlycon console=ttyPS1,115200 clk_ignore_unused root=/dev/mmcblk1p2 rootwait rw cma=1000M '
booti 0x00200000 - 0x00100000

