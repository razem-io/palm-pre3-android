/*
 * The fences of Linux 3.4 on top of those of 4.9, only what msm_fb needs.
 * Android gets a file it can wait on; the display counts a timeline up.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/fence.h>
#include <linux/file.h>
#include <linux/sync_file.h>

struct sw_sync_timeline {
	char name[32];
	spinlock_t lock;
	u64 context;
	u32 value;
	struct list_head waiting;
};

struct sync_pt {
	struct fence base;
	struct list_head node;
	struct sw_sync_timeline *line;
};

/* Either a fence of somebody else or a file of ours. */
struct sync_fence {
	struct fence *fence;
	struct sync_file *file;
};

static const char *pt_driver(struct fence *fence)
{
	return "msm_fb";
}

static const char *pt_line(struct fence *fence)
{
	return container_of(fence, struct sync_pt, base)->line->name;
}

static bool pt_enable(struct fence *fence)
{
	return true;
}

static bool pt_signaled(struct fence *fence)
{
	struct sync_pt *pt = container_of(fence, struct sync_pt, base);

	return (s32)(pt->line->value - fence->seqno) >= 0;
}

static void pt_release(struct fence *fence)
{
	struct sync_pt *pt = container_of(fence, struct sync_pt, base);
	unsigned long flags;

	spin_lock_irqsave(&pt->line->lock, flags);
	list_del_init(&pt->node);
	spin_unlock_irqrestore(&pt->line->lock, flags);
	fence_free(fence);
}

static const struct fence_ops pt_ops = {
	.get_driver_name	= pt_driver,
	.get_timeline_name	= pt_line,
	.enable_signaling	= pt_enable,
	.signaled		= pt_signaled,
	.wait			= fence_default_wait,
	.release		= pt_release,
};

struct sw_sync_timeline *sw_sync_timeline_create(const char *name)
{
	struct sw_sync_timeline *line = kzalloc(sizeof(*line), GFP_KERNEL);

	if (!line)
		return NULL;
	strlcpy(line->name, name, sizeof(line->name));
	spin_lock_init(&line->lock);
	INIT_LIST_HEAD(&line->waiting);
	line->context = fence_context_alloc(1);
	return line;
}

void sw_sync_timeline_inc(struct sw_sync_timeline *line, u32 steps)
{
	struct sync_pt *pt, *next;
	unsigned long flags;

	spin_lock_irqsave(&line->lock, flags);
	line->value += steps;
	list_for_each_entry_safe(pt, next, &line->waiting, node)
		if (pt_signaled(&pt->base)) {
			list_del_init(&pt->node);
			fence_signal_locked(&pt->base);
		}
	spin_unlock_irqrestore(&line->lock, flags);
}

bool sw_sync_timeline_waiting(struct sw_sync_timeline *line)
{
	return !list_empty(&line->waiting);
}

struct sync_pt *sw_sync_pt_create(struct sw_sync_timeline *line, u32 value)
{
	struct sync_pt *pt = kzalloc(sizeof(*pt), GFP_KERNEL);
	unsigned long flags;

	if (!pt)
		return NULL;
	pt->line = line;
	fence_init(&pt->base, &pt_ops, &line->lock, line->context, value);
	spin_lock_irqsave(&line->lock, flags);
	if (pt_signaled(&pt->base)) {
		INIT_LIST_HEAD(&pt->node);
		fence_signal_locked(&pt->base);
	} else {
		list_add_tail(&pt->node, &line->waiting);
	}
	spin_unlock_irqrestore(&line->lock, flags);
	return pt;
}

void sync_pt_free(struct sync_pt *pt)
{
	fence_put(&pt->base);
}

/* Takes over the caller's reference, as in 3.4. */
struct sync_fence *sync_fence_create(const char *name, struct sync_pt *pt)
{
	struct sync_fence *f = kzalloc(sizeof(*f), GFP_KERNEL);

	if (!f)
		return NULL;
	f->file = sync_file_create(&pt->base);
	if (!f->file) {
		kfree(f);
		return NULL;
	}
	/* The file has its own. */
	fence_put(&pt->base);
	return f;
}

/* From here on the file belongs to the program that gets the number. */
void sync_fence_install(struct sync_fence *f, int fd)
{
	fd_install(fd, f->file->file);
	kfree(f);
}

struct sync_fence *sync_fence_fdget(int fd)
{
	struct sync_fence *f = kzalloc(sizeof(*f), GFP_KERNEL);

	if (!f)
		return NULL;
	f->fence = sync_file_get_fence(fd);
	if (!f->fence) {
		kfree(f);
		return NULL;
	}
	return f;
}

void sync_fence_put(struct sync_fence *f)
{
	if (f->fence)
		fence_put(f->fence);
	else
		fput(f->file->file);
	kfree(f);
}

int sync_fence_wait(struct sync_fence *f, long ms)
{
	long left = fence_wait_timeout(f->fence, true, msecs_to_jiffies(ms));

	return left < 0 ? left : left ? 0 : -ETIME;
}
