# The display drivers of the 3.4 port, see patch-video. Only msm_fb, the MDP 4
# and the MDDI link of this phone are left.
ccflags-y := -I$(src)/compat -I$(src) -include $(src)/compat/compat.h
ccflags-y += -DCONFIG_FB_MSM_HDPI -DCONFIG_FB_MSM_LCDC_HW -DCONFIG_FB_MSM_TRIPLE_BUFFER
ccflags-y += -DCONFIG_FB_MSM_MDP_HW -DCONFIG_FB_MSM_MDP40 -DCONFIG_FB_MSM_MDDI
ccflags-y += -DCONFIG_FB_MSM_OVERLAY -DCONFIG_FB_MSM_NO_MDP_PIPE_CTRL
ccflags-y += -DCONFIG_FB_MSM_TVOUT_NONE -DCONFIG_FB_MSM_DEFAULT_DEPTH_RGBA8888
obj-y := msm_fb.o msm_fb_panel.o mdp.o mdp4_util.o mdp4_overlay.o
obj-y += mdp4_overlay_mddi.o mdp_dma.o mdp_dma_s.o mdp_dma_tv.o mdp_vsync.o
obj-y += mdp_cursor.o mddi.o mddihost.o mddihosti.o mddi_nt35560.o rib_fence.o rib_fb.o leds-lm3528.o
CFLAGS_rib_fb.o := -I$(srctree)/arch/arm/mach-msm
