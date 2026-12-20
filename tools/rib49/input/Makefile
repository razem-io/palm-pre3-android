# Power chip with keyboard and touch screen, see patch-input.
ccflags-y := -I$(src)/compat -I$(srctree)/drivers/video/fbdev/rib/compat
ccflags-y += -I$(srctree)/arch/arm/mach-msm -DCONFIG_MFD_PM8XXX_IRQ -DCONFIG_GPIO_PM8XXX
ccflags-y += -include $(srctree)/drivers/video/fbdev/rib/compat/compat.h
obj-y := rib_pm8058.o pm8xxx-irq.o pm8xxx-gpio.o pmic8xxx-keypad.o
obj-y += rib_touch.o cy8ctma300_rib.o ctp_uart.o
obj-$(CONFIG_RIB_TEST) += rib_test.o
