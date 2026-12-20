# Android 8.1 for the Palm Pre 3: no phone calls, camera, sensors or
# Bluetooth yet. 512 MB of memory, so the settings of Android Go.
$(call inherit-product, build/target/product/go_defaults_512.mk)
$(call inherit-product, build/target/product/languages_full.mk)
$(call inherit-product, build/target/product/generic_no_telephony.mk)
$(call inherit-product, device/palm/rib/device.mk)
$(call inherit-product, vendor/lineage/config/common_mini.mk)

PRODUCT_NAME := lineage_rib
PRODUCT_DEVICE := rib
PRODUCT_BRAND := Palm
PRODUCT_MODEL := Pre 3
PRODUCT_MANUFACTURER := HP
PRODUCT_LOCALES := de_DE en_US
