# The link to the modem from the 3.4 port, see patch-modem.
ccflags-y := -I$(src)/compat -I$(src) -I$(srctree)/arch/arm/mach-msm
ccflags-y += -include $(src)/compat/modem.h
# They start in this order, as in 3.4: smd already needs the two before it.
obj-y := modem_notifier.o smem_log.o smd.o smd_private.o smd_debug.o
obj-y += remote_spinlock.o smd_tty.o smd_qmi.o smd_pkt.o smd_nmea.o
obj-y += smd_rpcrouter.o smd_rpcrouter_clients.o smd_rpcrouter_device.o
obj-y += smd_rpcrouter_servers.o smd_rpcrouter_xdr.o rpcrouter_smd_xprt.o
obj-y += rpc_server_dog_keepalive.o rpc_server_time_remote.o rpc_dog_keepalive.o
obj-y += dal.o dal_axi.o smd_rpc_sym.o rib_smd.o i2c-msm.o rtc-msm.o
obj-y += rib_sleep.o rib_resume.o scorpion_arch_init.o
obj-$(CONFIG_NET) += msm_rmnet.o
obj-$(CONFIG_POWER_SUPPLY) += rib_power.o
obj-$(CONFIG_MMC_MSM) += rib_wifi.o
