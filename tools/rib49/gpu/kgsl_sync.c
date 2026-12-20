/*
 * Files that tell when the graphics part has reached a timestamp. The driver
 * of Linux 3.4 used the fences of Android, which 4.9 has in another form.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/fence.h>
#include <linux/file.h>
#include <linux/sync_file.h>
#include <linux/uaccess.h>

#include "kgsl_sync.h"

struct kgsl_fence {
	struct fence base;
	spinlock_t lock;
};

/* Programs recognize by this name that they need not wait: there is one ring,
 * so whatever they draw later also runs later. */
static const char *kgsl_fence_driver(struct fence *fence)
{
	return "kgsl";
}

static const char *kgsl_fence_line(struct fence *fence)
{
	return "kgsl-3d0";
}

static bool kgsl_fence_enable(struct fence *fence)
{
	return true;
}

static const struct fence_ops kgsl_fence_ops = {
	.get_driver_name	= kgsl_fence_driver,
	.get_timeline_name	= kgsl_fence_line,
	.enable_signaling	= kgsl_fence_enable,
	.wait			= fence_default_wait,
};

static void kgsl_fence_event_cb(struct kgsl_device *device, void *priv,
	u32 context_id, u32 timestamp, u32 type)
{
	struct kgsl_fence *f = priv;

	fence_signal(&f->base);
	fence_put(&f->base);
}

int kgsl_add_fence_event(struct kgsl_device *device,
	u32 context_id, u32 timestamp, void __user *data, int len,
	struct kgsl_device_private *owner)
{
	struct kgsl_timestamp_event_fence priv;
	struct kgsl_context *context;
	struct kgsl_fence *f;
	struct sync_file *file;
	int ret;

	if (len != sizeof(priv))
		return -EINVAL;
	context = kgsl_context_get_owner(owner, context_id);
	if (!context)
		return -EINVAL;
	ret = -ENOMEM;
	f = kzalloc(sizeof(*f), GFP_KERNEL);
	if (!f)
		goto put_context;
	spin_lock_init(&f->lock);
	fence_init(&f->base, &kgsl_fence_ops, &f->lock,
		   context->timeline->fences, timestamp);
	/* The file takes a reference, the event keeps the first one. */
	file = sync_file_create(&f->base);
	if (!file)
		goto put_fence;
	ret = get_unused_fd_flags(O_CLOEXEC);
	if (ret < 0)
		goto put_file;
	priv.fence_fd = ret;
	ret = copy_to_user(data, &priv, sizeof(priv)) ? -EFAULT : 0;
	if (!ret)
		ret = kgsl_add_event(device, context_id, timestamp,
				     kgsl_fence_event_cb, f, owner);
	if (ret)
		goto put_fd;
	fd_install(priv.fence_fd, file->file);
	kgsl_context_put(context);
	return 0;

put_fd:
	put_unused_fd(priv.fence_fd);
put_file:
	fput(file->file);
put_fence:
	fence_put(&f->base);
put_context:
	kgsl_context_put(context);
	return ret;
}

int kgsl_sync_timeline_create(struct kgsl_context *context)
{
	context->timeline = kzalloc(sizeof(*context->timeline), GFP_KERNEL);
	if (!context->timeline)
		return -ENOMEM;
	context->timeline->fences = fence_context_alloc(1);
	return 0;
}

void kgsl_sync_timeline_destroy(struct kgsl_context *context)
{
	kfree(context->timeline);
}
