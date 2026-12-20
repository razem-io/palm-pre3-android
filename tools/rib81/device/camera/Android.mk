LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := camera.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := camera.cpp
LOCAL_STATIC_LIBRARIES := android.hardware.camera.common@1.0-helper
LOCAL_SHARED_LIBRARIES := liblog libcutils libutils libhardware libjpeg \
    libcamera_metadata android.hardware.graphics.mapper@2.0 libhidlbase
LOCAL_C_INCLUDES := system/media/camera/include
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter -O3
include $(BUILD_SHARED_LIBRARY)
