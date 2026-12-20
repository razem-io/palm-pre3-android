#ifndef __RIB_ASHMEM_H
#define __RIB_ASHMEM_H
struct file;
int get_ashmem_file(int fd, struct file **filp, struct file **vm_file,
		    unsigned long *len);
void put_ashmem_file(struct file *file);
#endif
