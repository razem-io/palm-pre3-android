/*
 * Preloaded into a program, this saves everything it sends to the GPU, so that
 * the commands of two drivers can be compared with read-trace.
 *
 * Every submit becomes $KGSL_TRACE/NNN: first the list of command buffers,
 * then all GPU memory the program has mapped.
 */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

struct buffer { unsigned gpu, size, id; void *cpu; };
static struct buffer all[4000];
static int used, submits;

static struct buffer *find(unsigned key)
{
    for (int i = 0; i < used; i++)
        if (all[i].size && (all[i].gpu == key || (all[i].id && all[i].id << 12 == key)))
            return all + i;
    return NULL;
}

static void add(unsigned gpu, unsigned size, unsigned id, void *cpu)
{
    struct buffer *b = find(gpu);
    if (!b && used < 4000)
        b = all + used++;
    if (b)
        b->gpu = gpu, b->size = size, b->id = id, b->cpu = cpu;
}

static void save(unsigned *req)
{
    const char *dir = getenv("KGSL_TRACE");
    char path[200];
    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/%03d", dir, submits++);
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    /* drawctxt, address, number, timestamp, flags; flag 4 marks a list */
    unsigned one[4] = {req[1], 0, req[2], 0};
    unsigned *ib = req[4] & 4 ? (unsigned *)req[1] : one, n = req[4] & 4 ? req[2] : 1;
    write(f, &n, 4);
    write(f, ib, n * 16);
    for (int i = 0; i < used; i++)
        if (all[i].size && all[i].cpu && all[i].size <= 1 << 20) {
            write(f, all + i, 8);
            write(f, all[i].cpu, all[i].size);
        }
    close(f);
}

int ioctl(int fd, int request, ...)
{
    va_list v;
    va_start(v, request);
    unsigned *a = va_arg(v, unsigned *);
    va_end(v);
    unsigned type = (unsigned)request >> 8 & 0xff, nr = request & 0xff;
    if (type == 9 && nr == 0x10)
        save(a);
    int r = syscall(__NR_ioctl, fd, request, a);
    if (type != 9 || r)
        return r;
    if (nr == 0x2f)
        add(a[0], a[1], 0, NULL);
    if (nr == 0x34)
        add(a[4], a[2], a[0], NULL);
    if (nr == 0x15)
        add(a[1], a[2], 0, (void *)a[4]);
    if (nr == 0x23)
        add(a[0], 4096, 0, (void *)a[1]);
    if ((nr == 0x21 || nr == 0x24) && find(a[0]))
        find(a[0])->size = 0;
    return r;
}

void *mmap64(void *at, size_t size, int prot, int flags, int fd, long long offset)
{
    void *p = (void *)syscall(__NR_mmap2, at, size, prot, flags, fd, (unsigned)offset >> 12);
    if ((unsigned)p > 0xfffff000u)
        return MAP_FAILED;
    struct buffer *b = fd >= 0 && offset ? find(offset) : NULL;
    if (b)
        b->cpu = p;
    return p;
}

void *mmap(void *at, size_t size, int prot, int flags, int fd, off_t offset)
{
    return mmap64(at, size, prot, flags, fd, (unsigned)offset);
}
