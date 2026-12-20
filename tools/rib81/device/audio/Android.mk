LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := audio.primary.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := rib-audio.c
LOCAL_C_INCLUDES := external/tinyalsa/include external/tinyalsa/include/tinyalsa
LOCAL_SHARED_LIBRARIES := liblog libtinyalsa
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -DRIB34 -w
include $(BUILD_SHARED_LIBRARY)

# Shows whether the microphone hears something.
include $(CLEAR_VARS)
LOCAL_MODULE := rib-mic
LOCAL_SRC_FILES := rib-audio.c
LOCAL_C_INCLUDES := external/tinyalsa/include external/tinyalsa/include/tinyalsa
LOCAL_SHARED_LIBRARIES := liblog libtinyalsa
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -DRIB_TOOL -DRIB34 -w
include $(BUILD_EXECUTABLE)
