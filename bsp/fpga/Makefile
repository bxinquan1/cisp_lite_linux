

all:
	dtc -I dts -O dtb -@ -o cisp_lite_kv260_pl.dtbo cisp_lite_kv260_pl.dtsi
	echo "all:{cisp_lite_kv260_wrapper.bit}" > Full_Bitstream.bif
	bootgen -w -image Full_Bitstream.bif -arch zynqmp -process_bitstream bin

clean:
	rm -rdf *.dtbo *.dtb *.bit.bin *.bif


