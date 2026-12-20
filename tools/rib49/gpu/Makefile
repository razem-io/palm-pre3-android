# Graphics driver of the 3.4 port, see patch-gpu.
ccflags-y := -I$(src)/compat -I$(src) -I$(srctree)/arch/arm/mach-msm
ccflags-y += -include $(src)/compat/gpu.h
obj-y := kgsl.o kgsl_trace.o kgsl_sharedmem.o kgsl_pwrctrl.o kgsl_pwrscale.o
obj-y += kgsl_mmu.o kgsl_gpummu.o kgsl_snapshot.o kgsl_events.o
obj-y += adreno.o adreno_ringbuffer.o adreno_drawctxt.o adreno_postmortem.o
obj-y += adreno_snapshot.o adreno_a2xx.o adreno_a2xx_trace.o
obj-y += adreno_a2xx_snapshot.o adreno_a3xx.o adreno_a3xx_trace.o
obj-y += adreno_a3xx_snapshot.o
obj-$(CONFIG_DEBUG_FS) += kgsl_debugfs.o adreno_debugfs.o
obj-y += genlock.o kgsl_sync.o rib_gpu.o
