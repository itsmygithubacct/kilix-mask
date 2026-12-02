/*
 * The terminal front end: events in, frames out.
 *
 * Everything that decides what an edit means lives in kilix_mask_edit.h.
 * What is left here is the part that genuinely needs a terminal - reading
 * the pointer, placing it in the frame, and getting pixels back out - and
 * it is deliberately thin, because this is the part no test can reach.
 */

#include "kmask_run.h"
#include "kmask_ui.h"

#include "kilix_mask_rects.h"

#include "kitty_terminal_session.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define POLL_INTERVAL_MS 40

/*
 * How long a decomposition may take before it stops being recomputed by
 * itself.
 *
 * Measured, not guessed - benchmarks/bench_rects.c is where the numbers
 * come from and what keeps them honest: a land-desktop walkable map at
 * cell 6 is a 214x120 grid and decomposes in well under a millisecond,
 * and even a 1080p per-pixel mask is tens of milliseconds now that the
 * cover resumes its seek.
 *
 * A budget rather than a grid-size cutoff, because the cutoff would have
 * been calibrated on one machine and this fleet runs the same tools on
 * far slower ones.  The first count that overruns turns the automatic
 * refresh off for the session; the operator can still ask for one.
 */
#define RECT_BUDGET_MS 8.0

/* One short of the presenter's own limit, leaving room for the status
 * strip's rectangle without tipping it into a full frame. */
#define EDIT_DAMAGE_MAX 15

typedef struct app {
    kmaskedit *editor;
    kmask *mask;
    const char *path;
    char message[160];
    bool help;
    bool erase;
    bool baseline_pending;
    int page;
    int hover_key;
    bool chrome_dirty;
    bool quitting;
    bool confirm_quit;
    const kmask_marks *marks;
    bool show_marks;
    bool show_labels;

    /* The decomposition count, and what it was counted from. */
    size_t rect_count;
    uint64_t rect_revision;
    uint8_t rect_region;
    bool rect_known;
    bool rect_auto;
    int rect_cap;
} app;

/*
 * The session, for the fatal-signal path only.  A handler cannot take a
 * lock or free anything, so this exists purely so the terminal is handed
 * back before the process dies rather than left in the alternate screen
 * with a hidden cursor.
 */
static kittyts_session *g_session;

static void restore_and_die(int signal_number)
{
    if (g_session != NULL) {
        kittyts_emergency_restore(g_session);
    }
    _exit(128 + signal_number);
}

static void install_handlers(void)
{
    static const int fatal[] = {SIGINT, SIGTERM, SIGHUP, SIGSEGV, SIGBUS,
                                SIGFPE, SIGILL, SIGABRT};
    struct sigaction action;

    (void)memset(&action, 0, sizeof(action));
    action.sa_handler = restore_and_die;
    (void)sigemptyset(&action.sa_mask);
    for (size_t i = 0u; i < sizeof(fatal) / sizeof(fatal[0]); i++) {
        (void)sigaction(fatal[i], &action, NULL);
    }
    /* A terminal that goes away mid-write must not kill us before the
     * restore runs. */
    (void)signal(SIGPIPE, SIG_IGN);
}

static double now_ms(void)
{
    struct timespec at;

    (void)clock_gettime(CLOCK_MONOTONIC, &at);
    return (double)at.tv_sec * 1000.0 + (double)at.tv_nsec / 1e6;
}

/*
 * Recount the rectangles the active region would decompose into.
 *
 * Skipped mid-stroke: the number is of no use while it is still being
 * painted, and the work would land on every drag event.  `forced` is the
 * operator asking for one anyway, which is the only way to get a fresh
 * count once the automatic refresh has turned itself off.
 */
static void refresh_rect_count(app *state, bool forced)
{
    const uint8_t region = kmaskedit_get_region(state->editor);
    const uint64_t revision = kmaskedit_revision(state->editor);
    kmask_rect bounds;
    size_t needed = 0u;
    double started;

    if (kmaskedit_stroking(state->editor)) {
        return;
    }
    if (state->rect_known && revision == state->rect_revision &&
        region == state->rect_region) {
        return;
    }
    if (!state->rect_auto && !forced) {
        return;   /* left marked stale; see rect_stale below */
    }
    started = now_ms();
    /* No output buffer: this only wants the count, and asking for one
     * costs nothing but the sweep that has to happen regardless. */
    (void)kmask_decompose(state->mask, region, &bounds, NULL, 0u, &needed);
    if (now_ms() - started > RECT_BUDGET_MS) {
        state->rect_auto = false;
    }
    state->rect_count = needed;
    state->rect_revision = revision;
    state->rect_region = region;
    state->rect_known = true;
    state->chrome_dirty = true;
}

static void say(app *state, const char *text)
{
    (void)snprintf(state->message, sizeof(state->message), "%s", text);
    state->chrome_dirty = true;
}

static void save(app *state)
{
    if (state->path == NULL) {
        say(state, "no path to save to; pass one on the command line");
        return;
    }
    /* Finish a held stroke first, so the saved point in the history
     * covers exactly the cells written to disk. */
    if (kmaskedit_stroking(state->editor))
        kmaskedit_release(state->editor, -1, -1);
    if (!kmask_save(state->mask, state->path)) {
        say(state, "save failed");
        return;
    }
    kmaskedit_mark_saved(state->editor);
    say(state, "saved");
}

/* Returns false when the key means "stop". */
static bool handle_key(app *state, const kittykb_event *event, int view_w,
                       int view_h)
{
    kmaskedit *editor = state->editor;
    const uint32_t key = (event->modifiers & KITTYKB_MOD_SHIFT) && event->shifted_key
                             ? event->shifted_key : event->key;

    if (event->action == KITTYKB_ACTION_RELEASE) {
        return true;
    }
    /* Any key clears a transient message, so a stale "saved" does not sit
     * there through the next ten edits. */
    if (state->message[0] != '\0') {
        state->message[0] = '\0';
        state->chrome_dirty = true;
    }
    if (key >= '1' && key <= '9') {
        kmaskedit_set_region(editor, (uint8_t)(key - '0'));
        state->chrome_dirty = true;
        return true;
    }
    if (key == 'b' || key == 'r' || key == 'w' || key == 'p') state->erase = false;
    switch (key) {
    case '~': state->page = (state->page + 1) % kmask_ui_pages(view_w); break;
    case 'e': state->erase = true; kmaskedit_set_tool(editor, KMASKEDIT_TOOL_BRUSH); break;
    case 'S': kmaskedit_set_brush(editor, 5); break;
    case 'M': kmaskedit_set_brush(editor, 21); break;
    case 'L': kmaskedit_set_brush(editor, 51); break;
    case '<':
    case '>': {
        int region = kmaskedit_get_region(editor) + (key == '>' ? 1 : -1);
        if (region >= 1 && region <= 255) kmaskedit_set_region(editor, (uint8_t)region);
        break;
    }
    case 'q':
        /* A held key must not confirm the discard; only a fresh press. */
        if (event->action == KITTYKB_ACTION_REPEAT) return true;
        if (kmaskedit_modified(editor) && !state->confirm_quit) {
            state->confirm_quit = true;
            say(state, "Unsaved changes: choose Close again to discard, or Save to keep.");
            return true;
        }
        return false;
    case 's':
        save(state);
        break;
    case 'b': kmaskedit_set_tool(editor, KMASKEDIT_TOOL_BRUSH); break;
    case 'r': kmaskedit_set_tool(editor, KMASKEDIT_TOOL_RECT); break;
    case 'w': kmaskedit_set_tool(editor, KMASKEDIT_TOOL_WAND); break;
    case 'p': kmaskedit_set_tool(editor, KMASKEDIT_TOOL_PICK); break;
    case '[':
        kmaskedit_set_brush(editor, kmaskedit_get_brush(editor) - 2);
        break;
    case ']':
        kmaskedit_set_brush(editor, kmaskedit_get_brush(editor) + 2);
        break;
    case ',':
        kmaskedit_set_wand_tolerance(
            editor, kmaskedit_get_wand_tolerance(editor) - 4);
        break;
    case '.':
        kmaskedit_set_wand_tolerance(
            editor, kmaskedit_get_wand_tolerance(editor) + 4);
        break;
    case 'g':
        kmaskedit_set_grid(editor, !kmaskedit_get_grid(editor));
        break;
    case 'f':
        kmaskedit_fit(editor);
        break;
    case '+':
    case '=':
        kmaskedit_zoom(editor, 1, view_w / 2, view_h / 2);
        break;
    case '-':
        kmaskedit_zoom(editor, -1, view_w / 2, view_h / 2);
        break;
    case 'u':
        if (!kmaskedit_undo(editor)) {
            say(state, "nothing to undo");
        }
        break;
    case 'R':
        if (!kmaskedit_redo(editor)) {
            say(state, "nothing to redo");
        }
        break;
    case 'c':
        kmaskedit_clear_region(editor, kmaskedit_get_region(editor));
        break;
    case 'B':
    case 'x': {
        /* Walk-behind regions carry the y a character passes in front of.
         * Set from the cursor rather than typed, because the number only
         * means anything relative to the picture underneath it. */
        kmask *mask = kmaskedit_mask(editor);
        const uint8_t region = kmaskedit_get_region(editor);
        int cy = 0;
        char text[24];

        if (region == 0u) {
            say(state, "region 0 is the absence of a region; pick 1-9");
            break;
        }
        if (key == 'x') {
            (void)kmaskedit_set_baseline(editor, region, NULL);
            say(state, "baseline cleared");
        } else {
            if (!kmaskedit_hover_cell(editor, NULL, &cy)) {
                say(state, "point at the picture to set a baseline");
                break;
            }
            (void)snprintf(text, sizeof(text), "%d",
                           cy * kmask_cell(mask));
            if (!kmaskedit_set_baseline(editor, region, text)) {
                say(state, "this region has no room for another attribute");
                break;
            }
            say(state, "baseline set");
        }
        /* The marker spans the view, so patching the cursor's few cells
         * would leave the old line drawn. */
        kmaskedit_damage_all(editor);
        break;
    }
    case 'm':
        /* Off, outlines, outlines with labels - a busy room is more
         * legible without the text, and sometimes without either. */
        if (!state->show_marks) {
            state->show_marks = true;
            state->show_labels = false;
        } else if (!state->show_labels) {
            state->show_labels = true;
        } else {
            state->show_marks = false;
        }
        kmaskedit_damage_all(editor);
        break;
    case 'n':
        refresh_rect_count(state, true);
        say(state, kmaskedit_stroking(editor) ? "finish the stroke first"
                                              : "recounted");
        break;
    case '?':
        state->help = !state->help;
        kmaskedit_damage_all(editor);
        break;
    case KITTYKB_KEY_ESCAPE:
        if (state->help) {
            state->help = false;
            kmaskedit_damage_all(editor);
        } else {
            kmaskedit_cancel(editor);
        }
        break;
    case KITTYKB_KEY_LEFT:  case 'h': kmaskedit_pan(editor,  32,   0); break;
    case KITTYKB_KEY_RIGHT: case 'l': kmaskedit_pan(editor, -32,   0); break;
    case KITTYKB_KEY_UP:    case 'k': kmaskedit_pan(editor,   0,  32); break;
    case KITTYKB_KEY_DOWN:  case 'j': kmaskedit_pan(editor,   0, -32); break;
    default:
        return true;
    }
    /* Any key that got this far changed something the strip reports. */
    state->chrome_dirty = true;
    if (key != 'q') {
        state->confirm_quit = false;
    }
    return true;
}

static void draw_status(sr_canvas *frame, const app *state, int width,
                        int view_h)
{
    const kmask_ui_state chrome = {
        state->path, state->message, state->rect_count, state->rect_known,
        state->rect_known &&
            (kmaskedit_revision(state->editor) != state->rect_revision ||
             kmaskedit_get_region(state->editor) != state->rect_region),
        state->rect_cap, state->page, state->hover_key, state->erase
    };

    kmask_ui_status(frame, view_h, width, state->editor, &chrome);
}

static void handle_mouse(app *state, const kittyin_mouse_event *mouse,
                         int origin_x, int origin_y, int width, int view_h)
{
    /* A pixel report is relative to the terminal; the frame is centred
     * inside it, and the editor's view starts at the frame's corner. */
    const int x = (int)mouse->x - origin_x;
    const int y = (int)mouse->y - origin_y;

    int button = kmask_ui_button(width, x, y - view_h, state->page);
    if (button != state->hover_key) {
        state->hover_key = button;
        state->chrome_dirty = true;
    }
    if (state->help) {
        if (mouse->action == KITTYIN_MOUSE_PRESS) {
            state->help = false;
            kmaskedit_damage_all(state->editor);
        }
        return;
    }
    if (y >= view_h || y < 0 || x < 0 || x >= width) {
        if (kmaskedit_stroking(state->editor) && mouse->action == KITTYIN_MOUSE_RELEASE)
            kmaskedit_release(state->editor, x < 0 ? 0 : x >= width ? width-1 : x,
                              y < 0 ? 0 : y >= view_h ? view_h-1 : y);
        kmaskedit_hover(state->editor, -1, -1);
        if (mouse->action == KITTYIN_MOUSE_PRESS && mouse->button == 1 && button) {
            state->baseline_pending = button == 'B';
            if (state->baseline_pending) say(state, "Click the picture to place the baseline.");
            else {
                kittykb_event event = {.key = (uint32_t)button};
                if (!handle_key(state, &event, width, view_h)) state->quitting = true;
            }
        }
        return;
    }
    if (state->baseline_pending && mouse->action == KITTYIN_MOUSE_PRESS) {
        kittykb_event event = {.key = 'B'};
        kmaskedit_hover(state->editor, x, y);
        state->baseline_pending = false;
        (void)handle_key(state, &event, width, view_h);
        return;
    }
    switch ((kittyin_mouse_action)mouse->action) {
    case KITTYIN_MOUSE_PRESS:
        state->confirm_quit = false;
        kmaskedit_press(state->editor, x, y,
                        mouse->button == 3u || state->erase ? KMASKEDIT_BUTTON_ERASE
                                            : KMASKEDIT_BUTTON_PAINT);
        state->chrome_dirty = true;
        break;
    case KITTYIN_MOUSE_MOVE:
        /* Button 0 means no button is down, which is a hover; anything
         * else continues the stroke that press started. */
        if (mouse->button != 0u && kmaskedit_stroking(state->editor)) {
            kmaskedit_drag(state->editor, x, y);
        } else {
            kmaskedit_hover(state->editor, x, y);
        }
        state->chrome_dirty = true;
        break;
    case KITTYIN_MOUSE_RELEASE:
        kmaskedit_release(state->editor, x, y);
        state->chrome_dirty = true;
        break;
    case KITTYIN_MOUSE_WHEEL:
        if (mouse->wheel_y != 0) {
            kmaskedit_zoom(state->editor, mouse->wheel_y > 0 ? -1 : 1, x, y);
            state->chrome_dirty = true;
        }
        break;
    default:
        break;
    }
}

/* Pack only the damaged rows.  The packed buffer keeps the frame's full
 * layout, so a row slice can be converted in place and the patch
 * rectangles index into it unchanged; rows outside every patch are never
 * read.  Row spans are merged only where they overlap or touch: a cursor
 * near the top and the status strip at the bottom are converted apart
 * rather than as one band covering almost the whole frame.  Reports the
 * number of rows converted through *rows when given. */
static bool pack_damage_rows(const sr_canvas *frame, uint8_t *rgba,
                             const kmaskedit_rect *rects, size_t count,
                             size_t *rows)
{
    const int width = frame->w;
    const int height = frame->h;
    int starts[EDIT_DAMAGE_MAX + 1];
    int ends[EDIT_DAMAGE_MAX + 1];
    size_t spans = 0u;

    if (rows != NULL) {
        *rows = 0u;
    }
    /* Insertion sort by first row; there are at most a handful. */
    for (size_t i = 0u; i < count && spans < (size_t)EDIT_DAMAGE_MAX + 1u; i++) {
        const int y0 = rects[i].y0 < 0 ? 0 : rects[i].y0;
        const int y1 = rects[i].y1 > height ? height : rects[i].y1;
        size_t at = spans;

        if (y1 <= y0) {
            continue;
        }
        while (at > 0u && starts[at - 1u] > y0) {
            starts[at] = starts[at - 1u];
            ends[at] = ends[at - 1u];
            at--;
        }
        starts[at] = y0;
        ends[at] = y1;
        spans++;
    }
    for (size_t i = 0u; i < spans;) {
        const int y0 = starts[i];
        int y1 = ends[i];
        sr_canvas span;

        for (i++; i < spans && starts[i] <= y1; i++) {
            if (ends[i] > y1) { y1 = ends[i]; }
        }
        sr_canvas_wrap(&span, frame->px + (size_t)y0 * (size_t)width, width,
                       y1 - y0);
        if (!sr_pack_rgba(&span, rgba + (size_t)y0 * (size_t)width * 4u,
                          (size_t)width * (size_t)(y1 - y0) * 4u)) {
            return false;
        }
        if (rows != NULL) {
            *rows += (size_t)(y1 - y0);
        }
    }
    return true;
}

int kmask_run(kmaskedit *editor, kmask *mask, const char *path, int rect_cap,
              const kmask_marks *marks)
{
    kittyts_session session;
    kittyts_options options;
    app state;
    sr_canvas frame;
    uint8_t *rgba = NULL;
    int width;
    int height;
    int view_h;
    bool needs_full = true;
    int status = 0;

    if (editor == NULL || mask == NULL) {
        return 2;
    }
    (void)memset(&state, 0, sizeof(state));
    state.editor = editor;
    state.mask = mask;
    state.path = path;
    state.rect_cap = rect_cap;
    state.rect_auto = true;
    state.marks = marks;
    /* On by default: the reason to pass marks is to paint in relation to
     * them, so hiding them until asked would be the wrong way round. */
    state.show_marks = marks != NULL && marks->count > 0u;
    state.show_labels = true;

    kittyts_session_init(&session);
    kittyts_options_init(&options);
    /* ANY-event tracking, because the cursor has to follow the pointer
     * with no button held - the terminal hides the system pointer over a
     * graphics placement, so the editor draws its own. */
    options.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    options.pixel_mouse = true;
    options.framebuffer.max_width = 8192;
    options.framebuffer.max_height = 8192;
    options.focus_events = true;

    if (kittyts_start(&session, STDIN_FILENO, STDOUT_FILENO, &options) != 0) {
        (void)fprintf(stderr, "kilix-mask: %s\n",
                      errno == ENOTSUP
                          ? "this terminal does not support graphics"
                          : strerror(errno));
        return 1;
    }
    g_session = &session;
    install_handlers();

    width = kittyts_width(&session);
    height = kittyts_height(&session);
    view_h = height - KMASK_UI_STATUS_HEIGHT;
    if (view_h < 1 || !sr_canvas_init(&frame, width, height) ||
        !kmaskedit_set_view(editor, width, view_h)) {
        kittyts_stop(&session);
        g_session = NULL;
        (void)fprintf(stderr, "kilix-mask: terminal is too small\n");
        return 1;
    }
    rgba = malloc((size_t)width * (size_t)height * 4u);
    if (rgba == NULL) {
        sr_canvas_free(&frame);
        kittyts_stop(&session);
        g_session = NULL;
        return 1;
    }

    while (!state.quitting) {
        struct pollfd descriptor = {STDIN_FILENO, POLLIN, 0};
        kittyin_event event;
        int ready;

        if (kittyts_check_resize(&session, &width, &height)) {
            uint8_t *grown;

            view_h = height - KMASK_UI_STATUS_HEIGHT;
            sr_canvas_free(&frame);
            grown = realloc(rgba, (size_t)width * (size_t)height * 4u);
            if (grown == NULL || view_h < 1 ||
                !sr_canvas_init(&frame, width, height) ||
                !kmaskedit_set_view(editor, width, view_h)) {
                rgba = grown != NULL ? grown : rgba;
                status = 1;
                break;
            }
            rgba = grown;
            needs_full = true;
            state.chrome_dirty = true;
        }

        ready = poll(&descriptor, 1u, POLL_INTERVAL_MS);
        if (ready < 0 && errno != EINTR) {
            status = 1;
            break;
        }
        if (ready > 0 && kittyts_read_input(&session) < 0 && errno != EINTR) {
            status = 1;
            break;
        }
        while (kittyts_next_event(&session, &event)) {
            if (event.kind == KITTYIN_EVENT_KEY) {
                if (!handle_key(&state, &event.data.key, width, view_h)) {
                    state.quitting = true;
                    break;
                }
            } else if (event.kind == KITTYIN_EVENT_MOUSE) {
                handle_mouse(&state, &event.data.mouse,
                             kittyts_origin_x(&session),
                             kittyts_origin_y(&session), width, view_h);
            } else if (event.kind == KITTYIN_EVENT_FOCUS &&
                       !event.data.focus.focused) {
                /* The pointer is somewhere else now, so stop drawing a
                 * cursor that no longer tracks anything. */
                kmaskedit_hover(editor, -1, -1);
                kmaskedit_cancel(editor);
            }
        }
        if (state.quitting) {
            break;
        }
        if (kmaskedit_take_failure(editor)) {
            say(&state, "Out of memory: that edit was undone.");
        }

        refresh_rect_count(&state, false);
        {
            kmaskedit_rect rects[EDIT_DAMAGE_MAX + 1];
            kittyfb_rect patches[EDIT_DAMAGE_MAX + 1];
            size_t count = kmaskedit_take_damage(editor, rects,
                                                 EDIT_DAMAGE_MAX);

            if (count == 0u && !state.chrome_dirty && !needs_full) {
                continue;
            }
            if (needs_full || state.help) {
                /* The whole frame really did change: first paint, resize,
                 * or the help panel over everything. */
                kmaskedit_compose(editor, &frame, 0, 0);
                kmask_ui_baselines(&frame, editor, width, view_h);
                if (state.show_marks) {
                    kmask_marks_draw(&frame, editor, state.marks, width,
                                     view_h, state.show_labels);
                }
                draw_status(&frame, &state, width, view_h);
                if (state.help) {
                    kmask_ui_help(&frame, width, view_h);
                }
                state.chrome_dirty = false;
                if (!sr_pack_rgba(&frame, rgba,
                                  (size_t)width * (size_t)height * 4u)) {
                    status = 1;
                    break;
                }
                if (!kittyts_present(&session, rgba, width, height)) {
                    status = 1;
                    break;
                }
                needs_full = false;
                continue;
            }
            /*
             * Otherwise redraw only under the damage.  A hover move
             * damages a few dozen pixels of cursor; composing and packing
             * the whole frame for it costs tens of milliseconds at 1080p,
             * most of the poll interval, for pixels that did not change.
             * Every layer is drawn per rectangle because every layer
             * clips: the compositor honours the canvas clip and the
             * chrome is soft-raster primitives, so the pixels inside each
             * rectangle come out identical to a full redraw.
             */
            for (size_t i = 0u; i < count; i++) {
                sr_canvas_set_clip(&frame, rects[i].x0, rects[i].y0,
                                   rects[i].x1 - rects[i].x0,
                                   rects[i].y1 - rects[i].y0);
                kmaskedit_compose(editor, &frame, 0, 0);
                kmask_ui_baselines(&frame, editor, width, view_h);
                if (state.show_marks) {
                    kmask_marks_draw(&frame, editor, state.marks, width,
                                     view_h, state.show_labels);
                }
            }
            sr_canvas_reset_clip(&frame);
            if (state.chrome_dirty) {
                /* The strip redraws only when something it reports moved;
                 * anything that changes it sets the flag. */
                draw_status(&frame, &state, width, view_h);
                rects[count].x0 = 0;
                rects[count].y0 = view_h;
                rects[count].x1 = width;
                rects[count].y1 = height;
                count++;
                state.chrome_dirty = false;
            }
            if (!pack_damage_rows(&frame, rgba, rects, count, NULL)) {
                status = 1;
                break;
            }
            /* Copied field by field rather than cast.  The two structs
             * hold the same four ints in the same order, but relying on
             * that would make a reordering in either header a silent
             * corruption instead of a compile error. */
            for (size_t i = 0u; i < count; i++) {
                patches[i].x0 = rects[i].x0;
                patches[i].y0 = rects[i].y0;
                patches[i].x1 = rects[i].x1;
                patches[i].y1 = rects[i].y1;
            }
            if (!kittyts_present_damage(&session, rgba, width, height,
                                        patches, count)) {
                status = 1;
                break;
            }
        }
    }

    free(rgba);
    sr_canvas_free(&frame);
    kittyts_stop(&session);
    g_session = NULL;
    return status;
}
