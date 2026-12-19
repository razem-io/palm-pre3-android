/* Read-only lock for the internal storage, used inside msm_sdcc.c.
 * Only commands on this list ever reach the chip. Everything that could
 * change contents or lasting settings fails before it is sent. */
static int rib_mmc_allowed(unsigned opcode, unsigned arg)
{
	switch (opcode) {
	case 0: case 1: case 2: case 3: case 5: case 7: case 8: case 9:
	case 10: case 12: case 13: case 14: case 15: case 16:
	case 17: case 18:		/* read one block, read many blocks */
	case 19: case 21: case 23:	/* bus test, tuning, block count */
	case 41: case 52: case 55:	/* probing for SD and SDIO cards */
		return 1;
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
