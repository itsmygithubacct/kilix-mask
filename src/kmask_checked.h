/*
 * Checked size arithmetic for the mask and image readers.
 *
 * Every limit is a parameter so the 32-bit boundaries can be tested on a
 * 64-bit build: the readers pass the real limits, the tests pass
 * UINT32_MAX.
 */
#ifndef KMASK_CHECKED_H
#define KMASK_CHECKED_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* zlib measures buffers in uLong, which can be narrower than size_t. */
#define KMASK_ZLIB_LIMIT \
    ((unsigned long)ULONG_MAX < SIZE_MAX ? (size_t)ULONG_MAX : SIZE_MAX)

/* a * b into *out, when it does not exceed limit. */
static inline bool kmask_mul_within(size_t a, size_t b, size_t limit,
                                    size_t *out)
{
    if (a != 0u && b > limit / a) {
        return false;
    }
    *out = a * b;
    return true;
}

/* Ceiling division of positive ints, without forming value + by - 1,
 * which overflows for a value near INT_MAX. */
static inline int kmask_divide_up(int value, int by)
{
    return value / by + (value % by != 0 ? 1 : 0);
}

/* A PNG image's unfiltered size: per row, one filter byte and `stride`
 * data bytes of width * bits_per_pixel bits rounded up. */
static inline bool kmask_scanline_bytes(size_t width, size_t height,
                                        size_t bits_per_pixel, size_t limit,
                                        size_t *stride, size_t *total)
{
    size_t bits;

    if (limit < 8u ||
        !kmask_mul_within(width, bits_per_pixel, limit - 7u, &bits)) {
        return false;
    }
    *stride = (bits + 7u) / 8u;
    return kmask_mul_within(*stride + 1u, height, limit, total);
}

#endif
