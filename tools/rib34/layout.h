/* Where Android lies on the internal storage of this phone, in sectors.
 * Android 4.1.2 has the first half of the system area, see rib-storage.h. */
#define BOOT_START 1067648ULL
#define BOOT_SIZE 65536ULL
#define LVM_START 1133184ULL
#define OLD_START 3099392ULL            /* header of Android 4.1.2 */
#define SLOT_START (OLD_START+524288)   /* header of this system */
#define SLOT_SIZE 524288ULL
#define SYSTEM_START (SLOT_START+2048)  /* its SquashFS */
#define DATA_START (OLD_START+1048576)  /* shared, see internal.h */
#define DATA_SIZE 10289152ULL
