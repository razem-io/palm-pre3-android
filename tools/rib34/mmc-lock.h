/* Lock for the internal storage, used inside msm_sdcc.c. Only commands on
 * this list ever reach the chip. Writing fails before it is sent, unless it
 * was switched on (rib_mmc_write) and the whole write lies in one of the
 * three areas of Android 4.4. The boot loader, the device's identity, the
 * modem, webOS and the installed Android 4.1.2 stay out of reach. */
#define RIB_BOOT_START	1067648U	/* /boot, p14 */
#define RIB_BOOT_END	1133184U
#define RIB_SLOT_START	3623680U	/* second half of the system area */
#define RIB_SLOT_END	4147968U
#define RIB_DATA_START	4147968U	/* file system for user data */
#define RIB_DATA_END	14437120U

/* Mode 2 is for the setup image (tools/rib49/setup.c), which restores webOS
 * and installs Android: /boot and one area that it names, which must lie
 * behind the LVM metadata of p15 (it starts at 1133184, the first extent
 * 16512 sectors later). */
#define RIB_EXTENTS_START 1149696U

static int rib_mmc_write;
static unsigned int rib_mmc_area_start, rib_mmc_area_end;
#ifdef module_param
module_param(rib_mmc_area_start, uint, 0600);
module_param(rib_mmc_area_end, uint, 0600);
#endif

static int rib_mmc_setup(unsigned first, unsigned count)
{
	if (!count)
		return 0;
	if (first >= RIB_BOOT_START && first < RIB_BOOT_END &&
	    count <= RIB_BOOT_END - first)
		return 1;
	return rib_mmc_area_start >= RIB_EXTENTS_START &&
	       rib_mmc_area_end > rib_mmc_area_start &&
	       first >= rib_mmc_area_start && first < rib_mmc_area_end &&
	       count <= rib_mmc_area_end - first;
}

static int rib_mmc_inside(unsigned first, unsigned count)
{
	static const unsigned area[][2] = {
		{ RIB_BOOT_START, RIB_BOOT_END },
		{ RIB_SLOT_START, RIB_SLOT_END },
		{ RIB_DATA_START, RIB_DATA_END },
	};
	unsigned i;

	for (i = 0; i < sizeof(area) / sizeof(*area); i++)
		if (count && first >= area[i][0] && first < area[i][1] &&
		    count <= area[i][1] - first)
			return 1;
	return 0;
}

/* count: blocks of 512 bytes that follow, 0 for anything else. */
static int rib_mmc_allowed(unsigned opcode, unsigned arg, unsigned count)
{
	switch (opcode) {
	case 0: case 1: case 2: case 3: case 5: case 7: case 8: case 9:
	case 10: case 12: case 13: case 14: case 15: case 16:
	case 17: case 18:		/* read one block, read many blocks */
	case 19: case 21: case 23:	/* bus test, tuning, block count */
	case 41: case 52: case 55:	/* probing for SD and SDIO cards */
		return 1;
	case 24: case 25:		/* write one block, write many blocks */
		if (rib_mmc_write == 2)
			return rib_mmc_setup(arg, count);
		return rib_mmc_write == 1 && rib_mmc_inside(arg, count);
	case 6:
		/* SWITCH "write byte" for settings lost at power off:
		 * erase group size, bus width, timing, power class. */
		if (((arg >> 24) & 3) != 3 || (arg >> 26))
			return 0;
		switch ((arg >> 16) & 0xff) {
		case 175: case 183: case 185: case 187:
			return 1;
		}
		return 0;
	}
	return 0;
}
