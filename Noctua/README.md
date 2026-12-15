# Noctua (unmaintained)

This project is unmaintained and does not build on master (#126). Its `Src/`
holds old CubeMX copies of the USB files (`usb_device.c`, `usbd_conf.c`,
`usbh_conf.c`, ...) that clash with the shared ones in `Source/`, and the
image no longer fits the F427's RAM. It is not part of the top-level
`make all`.
