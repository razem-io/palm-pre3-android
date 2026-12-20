/*
 * What the display drivers of Linux 3.4 expect and 4.9 no longer has.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __RIB_VIDEO_COMPAT_H
#define __RIB_VIDEO_COMPAT_H

#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/gpio.h>
#include <linux/hrtimer.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <asm/cacheflush.h>
#include <asm/mach-types.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>
#include "rib_video.h"

#define __devinit
#define __devexit
#define __devinitdata
#define __devexit_p(x)	x
#define IRQF_DISABLED	0

/* Pin settings, rib_pins in the board file. */
enum { GPIO_CFG_INPUT, GPIO_CFG_OUTPUT };
enum { GPIO_CFG_NO_PULL, GPIO_CFG_PULL_DOWN, GPIO_CFG_KEEPER, GPIO_CFG_PULL_UP };
enum { GPIO_CFG_2MA, GPIO_CFG_4MA, GPIO_CFG_6MA, GPIO_CFG_8MA };
#define GPIO_CFG(pin, func, dir, pull, ma) \
	((pin) << 4 | (func) | (dir) << 14 | (pull) << 15 | (ma) << 17)
#define GPIO_CFG_ENABLE	0
int rib_mddi_max_rate(unsigned int hz);
void rib_pins(const unsigned int *pins, int count);
static inline int gpio_tlmm_config(unsigned int pin, int off)
{
	rib_pins(&pin, 1);
	return 0;
}

/* No unit that translates addresses on this chip. */
struct ion_client;
struct ion_handle;
enum { DISPLAY_READ_DOMAIN, DISPLAY_WRITE_DOMAIN, ROTATOR_SRC_DOMAIN };
enum { GEN_POOL };
#define msm_use_iommu()	0
#define msm_iommu_map_contig_buffer(phys, d, p, s, a, c, iova) \
	({ *(iova) = (phys); 0; })
#define msm_iommu_unmap_contig_buffer(iova, d, p, s)	do { } while (0)

#define msm_get_iommu_domain(n)	NULL
#define msm_iommu_get_ctx(name)	ERR_PTR(-ENODEV)
typedef unsigned long ion_phys_addr_t;
#define ION_HEAP(n)		(1 << (n))
enum { ION_SECURE, ION_CP_MM_HEAP_ID, ION_IOMMU_HEAP_ID };
#define ion_alloc(...)		((struct ion_handle *)ERR_PTR(-ENODEV))
#define ion_import_dma_buf(...)	((struct ion_handle *)ERR_PTR(-ENODEV))
#define ion_free(c, h)		do { } while (0)
#define ion_map_iommu(...)	(-ENODEV)
#define ion_unmap_iommu(...)	do { } while (0)
#define ion_phys(...)		(-ENODEV)
#define ion_handle_get_size(...) (-ENODEV)
#define msm_ion_secure_heap(h)	(-ENODEV)
#define msm_ion_unsecure_heap(h) (-ENODEV)
#define msm_ion_client_create(...) ((struct ion_client *)NULL)
#define kgsl_gem_obj_addr(...)	(-EINVAL)

/* No panel on the other kind of link. */
#define mipi_dsi_prepare_ahb_clocks()	do { } while (0)
#define mipi_dsi_unprepare_ahb_clocks()	do { } while (0)
#define mipi_dsi_prepare_clocks()	do { } while (0)
#define mipi_dsi_unprepare_clocks()	do { } while (0)
#define mipi_dsi_ahb_ctrl(on)		do { } while (0)
#define mipi_dsi_phy_ctrl(on)		do { } while (0)
#define mipi_dsi_clk_enable()		do { } while (0)
#define mipi_dsi_clk_disable()		do { } while (0)
#define WQ_NON_REENTRANT		0

struct switch_dev { int state; };

#define INIT_COMPLETION(x)	reinit_completion(&(x))
#define VM_RESERVED		(VM_DONTEXPAND | VM_DONTDUMP)
#define pgprot_writethroughcache(p) \
	__pgprot_modify(p, L_PTE_MT_MASK, L_PTE_MT_WRITETHROUGH)
#define pgprot_writebackcache(p) \
	__pgprot_modify(p, L_PTE_MT_MASK, L_PTE_MT_WRITEBACK)
#define pgprot_writebackwacache(p) \
	__pgprot_modify(p, L_PTE_MT_MASK, L_PTE_MT_WRITEALLOC)
#define dma_coherent_pre_ops()	dmb()
#define dma_coherent_post_ops()	dmb()
#define dma_cache_pre_ops(at, size, dir) \
	dmac_flush_range((void *)(at), (void *)(at) + (size))
#define dma_cache_post_ops(at, size, dir) \
	dmac_flush_range((void *)(at), (void *)(at) + (size))

static inline struct file *fget_light(unsigned int fd, int *needed)
{
	struct fd f = fdget(fd);

	*needed = f.flags & FDPUT_FPUT;
	return f.file;
}

static inline void *add_event_timer(void (*f)(void *), void *data)
{
	return NULL;
}
static inline void activate_event_timer(void *event, ktime_t at) {}
static inline void deactivate_event_timer(void *event) {}
static inline void destroy_event_timer(void *event) {}

/* Memory of Android's graphics, arrives with the graphics driver. */
static inline int get_pmem_file(unsigned int fd, unsigned long *start,
				unsigned long *vstart, unsigned long *end,
				struct file **file)
{
	return -EBADF;
}
static inline void put_pmem_file(struct file *file) {}
static inline unsigned long allocate_contiguous_memory_nomap(
	unsigned long size, int type, unsigned long align)
{
	return 0;
}
static inline void free_contiguous_memory_by_paddr(unsigned long at) {}

/* Fences between the display and Android, rib_fence.c. */
struct fence;
struct sync_fence;
struct sync_pt;
struct sw_sync_timeline;
struct sw_sync_timeline *sw_sync_timeline_create(const char *name);
void sw_sync_timeline_inc(struct sw_sync_timeline *line, u32 steps);
bool sw_sync_timeline_waiting(struct sw_sync_timeline *line);
struct sync_pt *sw_sync_pt_create(struct sw_sync_timeline *line, u32 value);
void sync_pt_free(struct sync_pt *pt);
struct sync_fence *sync_fence_create(const char *name, struct sync_pt *pt);
struct sync_fence *sync_fence_fdget(int fd);
void sync_fence_install(struct sync_fence *fence, int fd);
void sync_fence_put(struct sync_fence *fence);
int sync_fence_wait(struct sync_fence *fence, long ms);
#endif
