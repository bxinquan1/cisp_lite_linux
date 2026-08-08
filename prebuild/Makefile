
IMAGE_NAME=kv260_cisp_lite
all:
	mkimage -A arm -T script -C none -n "Boot script" -d boot.cmd boot/boot.scr
	sudo ./mkwic.sh --out ${IMAGE_NAME}.wic --boot boot/ --rootfs rootfs/ --boot-size 256 --image-size 4096
	zip ${IMAGE_NAME}.wic.zip ${IMAGE_NAME}.wic
	echo "==> Using balenaEtcher write ${IMAGE_NAME}.wic.zip to sd card"

clean:
	rm -rdf *.wic *.wic.zip boot/boot.scr

