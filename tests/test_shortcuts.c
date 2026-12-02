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
    kmaskedit_free(editor);
    kmask_free(mask);
    return 0;
}
