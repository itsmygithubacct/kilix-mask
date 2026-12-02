#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "kmask_marks.h"

static ssize_t read_marks(void *cookie, char *buffer, size_t size)
{
    int *reads = cookie;
    const char line[] = "point 1 2 ffffff label\n";
    if ((*reads)++ == 0) {
        assert(size >= sizeof(line) - 1);
        memcpy(buffer, line, sizeof(line) - 1);
        return sizeof(line) - 1;
    }
    errno = EIO;
    return -1;
}

FILE *__wrap_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode)
{
    static int reads;
    (void)path;
    return fopencookie(&reads, mode, (cookie_io_functions_t){.read = read_marks});
}

int main(void)
{
    kmask_marks marks;
    char reason[128];
    assert(!kmask_marks_load(&marks, "fixture", reason, sizeof(reason)));
    assert(marks.count == 0 && strstr(reason, "read failed"));
    return 0;
}
