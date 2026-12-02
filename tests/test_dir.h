/*
 * Where a suite writes its scratch files: the build directory it was
 * compiled for, so a BUILD_DIR override neither fails for want of build/
 * nor shares files with another tree.  Names carry the process id, so two
 * runs at once do not trample each other either.
 */
#ifndef KMASK_TEST_DIR_H
#define KMASK_TEST_DIR_H

#include <stdio.h>
#include <unistd.h>

#ifndef KMASK_TEST_DIR
#define KMASK_TEST_DIR "build"
#endif

static void test_path(char *out, size_t size, const char *stem,
                      const char *extension)
{
    (void)snprintf(out, size, "%s/%s-%ld%s", KMASK_TEST_DIR, stem,
                   (long)getpid(), extension);
}

#endif
