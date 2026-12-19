/* Contiguous memory for the KGSL ring buffer and status pages (at most 32 KiB
 * each). Sony used a reserved pool, compound pages are enough here. */
#ifndef _LINUX_MEMORY_ALLOC_H
#define _LINUX_MEMORY_ALLOC_H
#include <linux/mm.h>
#include <linux/gfp.h>
#include <asm/cacheflush.h>
static inline unsigned long allocate_contiguous_ebi_nomap(unsigned long size, unsigned long align)
{
	/* Buddy blocks are aligned to their own size. */
	unsigned long bytes = max(size, align);
	struct page *page = alloc_pages(GFP_KERNEL | __GFP_COMP | __GFP_ZERO, get_order(bytes));
	if (!page)
		return 0;
	/* The driver maps this uncached, so no dirty line may remain. */
	dmac_flush_range(page_address(page), page_address(page) + (PAGE_SIZE << get_order(bytes)));
	return page_to_phys(page);
}
static inline void free_contiguous_memory_by_paddr(unsigned long paddr)
{
	struct page *page = pfn_to_page(paddr >> PAGE_SHIFT);
	__free_pages(page, compound_order(page));
}
#endif
