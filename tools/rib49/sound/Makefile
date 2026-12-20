# Sound of the 3.4 port, see patch-sound.
ccflags-y := -I$(src)/compat -I$(src) -I$(srctree)/arch/arm/mach-msm
ccflags-y += -I$(srctree)/arch/arm/mach-msm/modem/compat
ccflags-y += -include $(src)/compat/sound.h -Wno-int-conversion
# They start in this order. The card comes last, it counts the routes.
obj-y := afe.o audio_interct.o mi2s.o audio_dev_ctl.o snddev_icodec.o
obj-y += audpp.o audpreproc.o adsp.o adsp_driver.o adsp_info.o lpa.o
obj-y += msm7kv2-dai.o msm7kv2-dsp.o msm7kv2-pcm.o
obj-y += rib_smps.o rib_sound.o msm7x30.o
