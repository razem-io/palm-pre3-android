# The gralloc and genlock parts of CyanogenMod 4.1, as Android 4.1 and 4.4 use
# them here. tools/rib81/prepare puts the sources into src.
LOCAL_PATH := $(call my-dir)
rib_gfx_flags := -w -DHAL_PIXEL_FORMAT_RGBA_5551=6 -DHAL_PIXEL_FORMAT_RGBA_4444=7 -Wno-error -Wno-c++11-narrowing -Wno-reserved-user-defined-literal -DNO_HW_VSYNC "-DASHMEM_CACHE_FLUSH_RANGE=_IO(0x77,11)"

include $(CLEAR_VARS)
LOCAL_MODULE := libgenlock
LOCAL_SRC_FILES := src/genlock.cpp rib-gfx-compat.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include $(LOCAL_PATH)/src
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_SHARED_LIBRARIES := liblog libcutils
LOCAL_CFLAGS := $(rib_gfx_flags) -DLOG_TAG=\"libgenlock\"
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := gralloc.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := $(addprefix src/,mapper.cpp gralloc.cpp alloc_controller.cpp pmemalloc.cpp \
    pmem_bestfit_alloc.cpp gpu.cpp ashmemalloc.cpp framebuffer.cpp)
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include $(LOCAL_PATH)/src frameworks/native/opengl/include
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_SHARED_LIBRARIES := liblog libcutils libutils libgenlock libGLESv1_CM
LOCAL_CFLAGS := $(rib_gfx_flags) -DLOG_TAG=\"gralloc\"
include $(BUILD_SHARED_LIBRARY)
