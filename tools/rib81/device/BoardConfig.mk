TARGET_BOARD_PLATFORM := msm7x30
TARGET_BOOTLOADER_BOARD_NAME := rib
TARGET_NO_BOOTLOADER := true
# tools/rib-kernel34 builds the kernel, tools/rib81/pack the file system.
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true

TARGET_ARCH := arm
TARGET_ARCH_VARIANT := armv7-a-neon
# Soong does not know the Scorpion. It is closest to this one.
TARGET_CPU_VARIANT := cortex-a8
TARGET_CPU_ABI := armeabi-v7a
TARGET_CPU_ABI2 := armeabi
ARCH_ARM_HAVE_NEON := true
TARGET_CPU_SMP := false

MALLOC_SVELTE := true
USE_OPENGL_RENDERER := true
# The Adreno libraries of 2012 have text relocations.
TARGET_NEEDS_PLATFORM_TEXT_RELOCATIONS := true
NUM_FRAMEBUFFER_SURFACE_BUFFERS := 2

DEVICE_MANIFEST_FILE := device/palm/rib/manifest.xml

BOARD_WPA_SUPPLICANT_DRIVER := NL80211
WPA_SUPPLICANT_VERSION := VER_0_8_X

USE_CAMERA_STUB := true
BOARD_HAVE_BLUETOOTH := false

TARGET_USERIMAGES_USE_EXT4 := true
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 1610612736
BOARD_USERDATAIMAGE_PARTITION_SIZE := 1073741824
BOARD_CACHEIMAGE_PARTITION_SIZE := 69206016
BOARD_CACHEIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_FLASH_BLOCK_SIZE := 512

# Programs are compiled on the Mac. The phone would need minutes.
WITH_DEXPREOPT := true
# A build for developers would leave out all apps, even the ones always on the
# screen, and the phone would interpret them.
WITH_DEXPREOPT_BOOT_IMG_AND_SYSTEM_SERVER_ONLY := false
