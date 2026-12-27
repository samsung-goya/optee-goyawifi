# OP-TEE for the Samsung Galaxy Tab 3 Lite (SM-T110, goyawifi)

OP-TEE OS 4.11 with a port to the Marvell PXA988/PXA986 (`core/arch/arm/plat-pxa988`). This folder has what is needed to start it on the tablet.

Samsung's bootloader (S-Boot) can only start a kernel. `shim/` looks like a kernel to it: it copies OP-TEE to 0x16800000 and starts it, and OP-TEE then starts Linux in the Non-secure world.

## Build

You need `podman`, `openssl`, `python3`, `mkbootimg` and an `arm-linux-gnu-` GCC, plus a kernel built from [android_kernel_samsung_goyawifi](https://github.com/samsung-goya/android_kernel_samsung_goyawifi) with OP-TEE support.

```sh
goyawifi/build.sh
goyawifi/mkbootimg.sh KERNEL_BUILD_DIR RAMDISK
```

The result is `goyawifi/out/boot-optee.img`, for the KERNEL partition (`mmcblk0p10`, 16 MiB). Keep a backup of the original partition: a bad image does not boot, and recovery is then needed to write a working one.

The first build creates `goyawifi/ta_sign.pem`, the key that signs trusted applications. Keep it secret and back it up.

## Security limits

This is a hobby port. Do not use it to protect anything valuable.

- There is no secure boot. Anyone who can write the KERNEL partition can replace OP-TEE.
- Linux code on the CPU cannot access OP-TEE's memory, but the DMA engine can. No way to block it was found.
- The hardware unique key comes from the chip ID, which is unique but not secret.
- The random number generator is seeded from memory timing noise, as no hardware generator is used.
- RPMB is not used. Rollback of secure storage is only detected until the next reboot.
