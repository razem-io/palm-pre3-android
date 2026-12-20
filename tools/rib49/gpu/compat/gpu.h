/*
 * What the graphics driver of Linux 3.4 expects and 4.9 no longer has.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __RIB_GPU_COMPAT_H
#define __RIB_GPU_COMPAT_H

#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/genalloc.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <asm/pgtable.h>

#include <asm/cacheflush.h>
#include "../../../../arch/arm/mm/dma.h"
#include <mach/irqs.h>

#define CONFIG_MSM_KGSL_PAGE_TABLE_SIZE	0xFFF0000
#define CONFIG_MSM_KGSL_MMU_PAGE_FAULT	1
#define CONFIG_MSM_KGSL_DISABLE_SHADOW_WRITES 1

#define __devinit
#define __devexit
#define __devexit_p(x)		x
#define INIT_COMPLETION(x)	reinit_completion(&(x))

/* Fences of 3.4. The files of this phone use genlock instead. */
struct sync_timeline { int unused; };
struct sync_pt { int unused; };

/* This chip has the old MMU inside the graphics part only. */
#define msm_soc_version_supports_iommu_v1()	0
#define cpu_is_msm8960()	0
#define cpu_is_msm8x60()	0
#define cpu_is_qsd8x50()	0
#define cpu_is_msm8625()	0
#define cpu_is_apq8064()	0

/* The voting for memory speed was never used on the MSM7x30. */
struct msm_bus_scale_pdata { int unused; };
#define msm_bus_scale_register_client(data)	0
#define msm_bus_scale_unregister_client(client)	do { } while (0)
#define msm_bus_scale_client_update_request(client, level) do { } while (0)

/* Android here takes its graphics memory from the driver itself. */
struct ion_client;
struct ion_handle;
#define msm_ion_client_create(heaps, name)	((struct ion_client *)NULL)
#define ion_import_dma_buf(client, fd)		((struct ion_handle *)ERR_PTR(-ENODEV))
#define ion_sg_table(client, handle)		((struct sg_table *)ERR_PTR(-ENODEV))
#define ion_free(client, handle)		do { } while (0)

/* Only needed without the MMU of the graphics part. */
#define allocate_contiguous_ebi_nomap(size, align)	0
#define free_contiguous_memory_by_paddr(address)	do { } while (0)

#define CONFIG_GENLOCK			1
#define CONFIG_GENLOCK_MISCDEVICE	1

#define pgprot_writethroughcache(prot) \
	__pgprot_modify(prot, L_PTE_MT_MASK, L_PTE_MT_WRITETHROUGH)
#define pgprot_writebackcache(prot) \
	__pgprot_modify(prot, L_PTE_MT_MASK, L_PTE_MT_WRITEBACK)

#define VM_RESERVED		VM_DONTDUMP
#define __GFP_NO_KSWAPD		0

static inline void dmac_clean_range(const void *from, const void *to)
{
	dmac_map_area(from, to - from, DMA_TO_DEVICE);
}

static inline void dmac_inv_range(const void *from, const void *to)
{
	dmac_map_area(from, to - from, DMA_FROM_DEVICE);
}

static inline unsigned long gen_pool_alloc_aligned(struct gen_pool *pool,
						   size_t size, unsigned int order)
{
	struct genpool_data_align align = { .align = 1 << order };

	return gen_pool_alloc_algo(pool, size, gen_pool_first_fit_align, &align);
}

/* With "io" it counts as waiting for the storage, so that the processor is not
 * slowed down meanwhile. In 3.4 this stood in adreno.c. */
#define kgsl_wait_event_interruptible_timeout(wq, condition, timeout, io)	\
({										\
	long __left = timeout;							\
	if (!(io))								\
		__left = wait_event_interruptible_timeout(wq, condition,	\
							  __left);		\
	else if (!___wait_cond_timeout_of(__left, condition))			\
		__left = ___wait_event(wq, ___wait_cond_timeout(condition),	\
				       TASK_INTERRUPTIBLE, 0, __left,		\
				       __ret = io_schedule_timeout(__ret));	\
	__left;									\
})

/* Is there nothing to wait for? As ___wait_cond_timeout, for any variable. */
#define ___wait_cond_timeout_of(left, condition)				\
({										\
	bool __done = (condition);						\
	if (__done && !left)							\
		left = 1;							\
	__done || !left;							\
})
#endif
