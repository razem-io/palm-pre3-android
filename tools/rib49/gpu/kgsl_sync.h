/*
 * Fence files for Linux 4.9, see kgsl_sync.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __KGSL_SYNC_H
#define __KGSL_SYNC_H

#include "kgsl_device.h"

struct sync_timeline {
	u64 fences;
};

int kgsl_add_fence_event(struct kgsl_device *device,
	u32 context_id, u32 timestamp, void __user *data, int len,
	struct kgsl_device_private *owner);
int kgsl_sync_timeline_create(struct kgsl_context *context);
void kgsl_sync_timeline_destroy(struct kgsl_context *context);

#endif /* __KGSL_SYNC_H */
