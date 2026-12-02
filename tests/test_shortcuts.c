#include "../src/kmask_run.c"
#include <assert.h>

int main(void)
{
    kmask *mask = NULL;
    kmaskedit *editor = NULL;
    assert(kmask_create(&mask, 16, 16, 1));
    assert(kmaskedit_create(&editor, mask, NULL));
    assert(kmaskedit_set_view(editor, 16, 16));
    app state = {.mask = mask, .editor = editor};
    kittykb_event key = {.key = 'r', .shifted_key = 'R', .modifiers = KITTYKB_MOD_SHIFT};
    kmaskedit_fill_all(editor, 1);
    assert(kmaskedit_undo(editor));
    handle_key(&state, &key, 16, 16);
    assert(kmask_get(mask, 0, 0) == 1);
    kmaskedit_hover(editor, 2, 3);
    key.key = 'b';
    key.shifted_key = 'B';
    handle_key(&state, &key, 16, 16);
    assert(strcmp(kmask_region_attr(mask, 1, "baseline"), "3") == 0);
    key.key = '/';
    key.shifted_key = '?';
    handle_key(&state, &key, 16, 16);
    assert(state.help);
    kmaskedit_mark_saved(editor);
    key = (kittykb_event){.key = 'x'};
    handle_key(&state, &key, 16, 16);
    assert(kmaskedit_modified(editor));
    assert(kmaskedit_undo(editor));
    assert(strcmp(kmask_region_attr(mask, 1, "baseline"), "3") == 0);
    assert(!kmaskedit_modified(editor));
    kmaskedit_press(editor, 4, 4, KMASKEDIT_BUTTON_ERASE);
    assert(kmaskedit_modified(editor));
    state.path = TEST_SAVE_PATH;
    save(&state);
    assert(!kmaskedit_stroking(editor) && !kmaskedit_modified(editor));
    unlink(state.path);
    kmaskedit_fill_all(editor, 2);
    key = (kittykb_event){.key = 'q', .action = KITTYKB_ACTION_PRESS};
    assert(handle_key(&state, &key, 16, 16));
    key.action = KITTYKB_ACTION_REPEAT;
    assert(handle_key(&state, &key, 16, 16));
    key.action = KITTYKB_ACTION_PRESS;
    assert(!handle_key(&state, &key, 16, 16));
    /* A cursor near the top and the status strip at the bottom convert
     * only their own rows, not everything between them. */
    {
        sr_canvas frame;
        uint8_t *rgba = calloc(64u * 48u, 4u);
        kmaskedit_rect rects[3] = {
            {.x0 = 10, .y0 = 2, .x1 = 20, .y1 = 6},
            {.x0 = 0, .y0 = 4, .x1 = 4, .y1 = 9},
            {.x0 = 0, .y0 = 44, .x1 = 64, .y1 = 48},
        };
        size_t rows = 0u;

        assert(rgba != NULL && sr_canvas_init(&frame, 64, 48));
        sr_clear(&frame, 0x102030u);
        assert(pack_damage_rows(&frame, rgba, rects, 3u, &rows));
        assert(rows == 7u + 4u);
        assert(rgba[(2u * 64u + 10u) * 4u] == 0x10 &&
               rgba[(8u * 64u + 0u) * 4u] == 0x10 &&
               rgba[(47u * 64u + 63u) * 4u] == 0x10);
        assert(rgba[(9u * 64u) * 4u] == 0 && rgba[(43u * 64u) * 4u] == 0);
        sr_canvas_free(&frame);
        free(rgba);
    }
    kmaskedit_free(editor);
    kmask_free(mask);
    return 0;
}
