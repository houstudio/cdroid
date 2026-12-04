/*
 * malloc_inuse.c - LD_PRELOAD shim publishing this process's glibc malloc
 * "in use" bytes (mallinfo2().uordblks when the toolchain has it, the older
 * mallinfo() otherwise) once a second to $MALLOC_INUSE_OUT.
 *
 * Why a preload: /proc exposes RSS/PSS/PrivateDirty/VmData, but the allocator's
 * own in-use accounting is only reachable from inside the process; the memory
 * trend's "InUse" line is exactly that number. No-op unless MALLOC_INUSE_OUT is
 * set in the environment (so the shim can be preloaded for a whole tree).
 *
 * The file is rewritten in place (open O_TRUNC + write); readers retry on a
 * short read, the sampler in memtrace.py already tolerates the race.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
#define HAVE_MALLINFO2 1
#endif

static size_t in_use_bytes(void)
{
#ifdef HAVE_MALLINFO2
    struct mallinfo2 mi = mallinfo2();
    return (size_t)mi.uordblks;
#else
    struct mallinfo mi = mallinfo();
    return (size_t)mi.uordblks;
#endif
}

static void* sample_loop(void* arg)
{
    const char* path = (const char*)arg;
    char buf[64];
    const struct timespec tick = { 1, 0 };

    for (;;) {
        int n = snprintf(buf, sizeof(buf), "%zu\n", in_use_bytes());
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) {
            ssize_t ignored = write(fd, buf, (size_t)n);
            (void)ignored;
            close(fd);
        }
        nanosleep(&tick, NULL);
    }
    return NULL;
}

__attribute__((constructor)) static void malloc_inuse_boot(void)
{
    const char* out = getenv("MALLOC_INUSE_OUT");
    if (out == NULL || out[0] == '\0')
        return;

    pthread_t tid;
    if (pthread_create(&tid, NULL, sample_loop, strdup(out)) == 0)
        pthread_detach(tid);
}
