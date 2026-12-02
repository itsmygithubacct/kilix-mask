/*
 * Size arithmetic at its limits.  Built with signed overflow trapping, so
 * a geometry check that overflows before it rejects fails here rather
 * than quietly computing a negative grid.
 */
#include "kilix_mask.h"
#include "kmask_checked.h"

#include <stdio.h>

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            (void)fprintf(stderr, "%s:%d: check failed: %s\n",                \
                          __FILE__, __LINE__, #condition);                    \
            return 1;                                                         \
        }                                                                     \
    } while (false)

int main(void)
{
    const size_t limit32 = UINT32_MAX;
    size_t product = 0u;
    size_t stride = 0u;
    size_t total = 0u;
    kmask *mask = NULL;

    /* Products either side of a 32-bit size_t. */
    CHECK(kmask_mul_within(65535u, 65537u, limit32, &product));
    CHECK(product == UINT32_MAX);
    CHECK(!kmask_mul_within(65536u, 65536u, limit32, &product));
    CHECK(kmask_mul_within(0u, SIZE_MAX, limit32, &product) && product == 0u);

    /* The largest image the reader accepts, 32768 square: 16-bit RGBA
     * scanlines need 8 GiB, which a 32-bit build cannot address, while
     * 8-bit grey fits. */
    CHECK(!kmask_scanline_bytes(32768u, 32768u, 64u, limit32, &stride,
                                &total));
    CHECK(kmask_scanline_bytes(32768u, 32768u, 8u, limit32, &stride, &total));
    CHECK(stride == 32768u && total == 32769u * 32768u);
    CHECK(kmask_scanline_bytes(3u, 1u, 1u, limit32, &stride, &total));
    CHECK(stride == 1u && total == 2u);
    CHECK(!kmask_scanline_bytes(SIZE_MAX, 1u, 8u, SIZE_MAX, &stride, &total));

    /* Ceiling division right up to INT_MAX. */
    CHECK(kmask_divide_up(INT_MAX, 1) == INT_MAX);
    CHECK(kmask_divide_up(INT_MAX, 64) == INT_MAX / 64 + 1);
    CHECK(kmask_divide_up(INT_MAX, INT_MAX) == 1);
    CHECK(kmask_divide_up(128, 64) == 2);

    /* A grid whose last cell edge lies past INT_MAX cannot be described
     * in source coordinates, so it is refused, without overflowing on
     * the way. */
    CHECK(!kmask_create(&mask, INT_MAX - 62, 64, 64));
    CHECK(mask == NULL);
    CHECK(!kmask_create(&mask, 64, INT_MAX, 64));
    CHECK(kmask_create(&mask, 64 * 1000 + 1, 64, 64));
    CHECK(kmask_grid_width(mask) == 1001 && kmask_grid_height(mask) == 1);
    kmask_free(mask);

    (void)printf("ok size arithmetic holds at its limits\n");
    return 0;
}
