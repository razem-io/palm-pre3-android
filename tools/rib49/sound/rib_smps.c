/*
 * Asks the modem for a steady supply while sound is on, as rpc_pmapp.c does in
 * Linux 3.4.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/mutex.h>
#include <linux/string.h>
#include "../../../arch/arm/mach-msm/modem/compat/mach/msm_rpcrouter.h"

#define PMAPP_PROGRAM		0x30000060
#define PMAPP_SMPS_MODE_VOTE	28

static DEFINE_MUTEX(rib_smps_lock);
static struct msm_rpc_endpoint *rib_pmapp;

static struct msm_rpc_endpoint *rib_smps_connect(void)
{
	static const u32 versions[] = {
		0x70001, 0x60001, 0x50001, 0x30001, 0x20001,
	};
	struct msm_rpc_endpoint *ept = ERR_PTR(-ENODEV);
	int i;

	for (i = 0; i < ARRAY_SIZE(versions) && IS_ERR(ept); i++)
		ept = msm_rpc_connect_compatible(PMAPP_PROGRAM, versions[i], 0);
	return ept;
}

int pmapp_smps_mode_vote(const char *voter, unsigned int supply,
			 unsigned int mode)
{
	struct {
		struct rpc_request_hdr hdr;
		__be32 arg[3];
	} req;
	struct {
		struct rpc_reply_hdr hdr;
		__be32 result;
	} rep;
	u32 name;
	int rc;

	memcpy(&name, voter, sizeof(name));
	req.arg[0] = cpu_to_be32(name);
	req.arg[1] = cpu_to_be32(supply);
	req.arg[2] = cpu_to_be32(mode);
	mutex_lock(&rib_smps_lock);
	if (IS_ERR_OR_NULL(rib_pmapp))
		rib_pmapp = rib_smps_connect();
	rc = PTR_ERR_OR_ZERO(rib_pmapp);
	if (!rc)
		rc = msm_rpc_call_reply(rib_pmapp, PMAPP_SMPS_MODE_VOTE, &req,
					sizeof(req), &rep, sizeof(rep), 5 * HZ);
	mutex_unlock(&rib_smps_lock);
	if (rc < 0)
		return rc;
	return rc < sizeof(rep) || rep.result ? -EIO : 0;
}
