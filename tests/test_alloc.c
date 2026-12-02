/*
 * Allocation failure in the middle of an edit or a decomposition.  Linked
 * with --wrap for malloc, calloc and realloc, so the count of calls before
 * the one that fails can be chosen per check.
 */
#include "kilix_mask_edit.h"
#include "kilix_mask_rects.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            (void)fprintf(stderr, "%s:%d: check failed: %s\n",                \
                          __FILE__, __LINE__, #condition);                    \
            return false;                                                     \
        }                                                                     \
    } while (false)

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *pointer, size_t size);

/* Calls left before one fails; negative never fails. */
static long fail_after = -1;

static bool should_fail(void)
{
    if (fail_after < 0) {
        return false;
    }
    return fail_after-- == 0;
}

void *__wrap_malloc(size_t size)
{
    return should_fail() ? NULL : __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    return should_fail() ? NULL : __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    return should_fail() ? NULL : __real_realloc(pointer, size);
}

static bool all_cells(const kmask *mask, uint8_t value)
{
    for (int cy = 0; cy < kmask_grid_height(mask); cy++) {
        for (int cx = 0; cx < kmask_grid_width(mask); cx++) {
            if (kmask_get(mask, cx, cy) != value) {
                return false;
            }
        }
    }
    return true;
}

/* A press whose undo entry cannot be stored must leave nothing that
 * Cancel cannot take back, and say so. */
static bool test_an_edit_without_undo_room_changes_nothing(void)
{
    kmask *mask = NULL;
    kmaskedit *editor = NULL;

    CHECK(kmask_create(&mask, 32, 32, 1));
    CHECK(kmaskedit_create(&editor, mask, NULL));
    CHECK(kmaskedit_set_view(editor, 32, 32));
    kmaskedit_mark_saved(editor);
    CHECK(!kmaskedit_take_failure(editor));

    fail_after = 0;
    kmaskedit_press(editor, 4, 4, KMASKEDIT_BUTTON_PAINT);
    fail_after = -1;
    kmaskedit_cancel(editor);
    CHECK(all_cells(mask, 0u));
    CHECK(!kmaskedit_modified(editor));
    CHECK(!kmaskedit_can_undo(editor));
    CHECK(kmaskedit_take_failure(editor));
    CHECK(!kmaskedit_take_failure(editor));

    /* Released instead of cancelled, the stroke is rolled back too. */
    fail_after = 0;
    kmaskedit_press(editor, 4, 4, KMASKEDIT_BUTTON_PAINT);
    fail_after = -1;
    kmaskedit_drag(editor, 20, 20);
    kmaskedit_release(editor, 20, 20);
    CHECK(all_cells(mask, 0u));
    CHECK(!kmaskedit_modified(editor));
    CHECK(kmaskedit_take_failure(editor));

    /* A fill that outgrows its first undo block part way through is
     * undone rather than left half painted. */
    fail_after = 1;
    kmaskedit_fill_all(editor, 3u);
    fail_after = -1;
    CHECK(all_cells(mask, 0u));
    CHECK(!kmaskedit_modified(editor));
    CHECK(!kmaskedit_can_undo(editor));
    CHECK(kmaskedit_take_failure(editor));

    /* And with memory back, the same edit works and undoes. */
    kmaskedit_fill_all(editor, 3u);
    CHECK(all_cells(mask, 3u));
    CHECK(!kmaskedit_take_failure(editor));
    CHECK(kmaskedit_undo(editor));
    CHECK(all_cells(mask, 0u));

    kmaskedit_free(editor);
    kmask_free(mask);
    return true;
}

/* A decomposition that runs out of memory part way must fail, never
 * succeed with a short or empty list of holes. */
static bool test_a_failed_sweep_is_not_a_success(void)
{
    kmask *mask = NULL;
    kmask_rect bounds;
    kmask_rect holes[4];
    size_t needed = 0u;

    CHECK(kmask_create(&mask, 4, 4, 1));
    for (int cy = 0; cy < 4; cy++) {
        for (int cx = 0; cx < 4; cx++) {
            kmask_set(mask, cx, cy, (uint8_t)(cx == 1 && cy == 2 ? 0u : 1u));
        }
    }
    CHECK(kmask_decompose(mask, 1u, &bounds, holes, 4u, &needed));
    CHECK(needed == 1u);

    for (long fail = 0; fail < 8; fail++) {
        bool ok;

        holes[0] = (kmask_rect){-1, -1, -1, -1};
        needed = 99u;
        fail_after = fail;
        ok = kmask_decompose(mask, 1u, &bounds, holes, 4u, &needed);
        fail_after = -1;
        if (ok) {
            CHECK(needed == 1u);
            CHECK(holes[0].x == 1 && holes[0].y == 2 &&
                  holes[0].w == 1 && holes[0].h == 1);
        } else {
            CHECK(needed == 0u);
        }
        needed = 99u;
        fail_after = fail;
        {
            const size_t written = kmask_cover(mask, 0u, holes, 4u, &needed);

            fail_after = -1;
            CHECK((written == 1u && needed == 1u) ||
                  (written == 0u && needed == 0u));
        }
    }
    kmask_free(mask);
    return true;
}

int main(void)
{
    if (!test_an_edit_without_undo_room_changes_nothing()) {
        return 1;
    }
    (void)printf("ok an edit without undo room changes nothing\n");
    if (!test_a_failed_sweep_is_not_a_success()) {
        return 1;
    }
    (void)printf("ok a failed sweep is not a success\n");
    return 0;
}
