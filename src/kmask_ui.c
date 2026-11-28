#include "kmask_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BAR_RGB 0x00181820u
#define BAR_EDGE_RGB 0x00303040u
#define TEXT_RGB 0x00C8C8D4u
#define DIM_RGB 0x00808894u
#define MARK_RGB 0x00FFB020u
#define PANEL_RGB 0x00101018u
#define PANEL_EDGE_RGB 0x00505068u

static const char *tool_name(kmaskedit_tool tool)
{
    switch (tool) {
    case KMASKEDIT_TOOL_BRUSH: return "brush";
    case KMASKEDIT_TOOL_RECT:  return "rect";
    case KMASKEDIT_TOOL_WAND:  return "wand";
    case KMASKEDIT_TOOL_PICK:  return "pick";
    default:                   return "?";
    }
}

/* The file name alone.  A full path is usually longer than the strip and
 * its interesting end is the one that would be cut off. */
static const char *base_name(const char *path)
{
    const char *slash;

    if (path == NULL) {
        return "(unsaved)";
    }
    slash = strrchr(path, '/');
    return slash != NULL ? slash + 1 : path;
}

typedef struct control { int key; const char *label; } control;

static const control controls[] = {
    {'b', "Brush"}, {'e', "Eraser"}, {'[', "Size -"}, {']', "Size +"},
    {'r', "Rectangle"}, {'u', "Undo"}, {'R', "Redo"}, {'s', "Save"},
    {'q', "Close"}, {'S', "Small (5)"}, {'M', "Medium (21)"}, {'L', "Large (51)"},
    {'w', "Wand"}, {'p', "Pick region"}, {',', "Tolerance -"}, {'.', "Tolerance +"},
    {'-', "Zoom out"}, {'+', "Zoom in"}, {'f', "Fit"}, {'g', "Grid"},
    {'<', "Region -"}, {'>', "Region +"}, {'c', "Clear region"}, {'?', "Help"},
    {'h', "Pan left"}, {'l', "Pan right"}, {'k', "Pan up"}, {'j', "Pan down"},
    {'m', "Marks"}, {'n', "Recount"}, {'B', "Set baseline"}, {'x', "Unset base"}
};

static int columns(int width)
{
    int n = width / (width >= 1800 ? 210 : 110);
    return n < 2 ? 2 : n > 9 ? 9 : n;
}

int kmask_ui_pages(int width)
{
    int per = columns(width) * 2 - 1;
    return ((int)(sizeof(controls) / sizeof(controls[0])) + per - 1) / per;
}

static control button_at(int width, int page, int slot)
{
    int per = columns(width) * 2 - 1;
    if (slot == per) return (control){'~', "More tools"};
    int index = (page % kmask_ui_pages(width)) * per + slot;
    return index < (int)(sizeof(controls) / sizeof(controls[0]))
        ? controls[index] : (control){0, ""};
}

int kmask_ui_button(int width, int x, int y, int page)
{
    if (width <= 0 || x < 0 || x >= width || y < 0 || y >= KMASK_UI_TOOLBAR_HEIGHT)
        return 0;
    return button_at(width, page, (y / 44) * columns(width) + x * columns(width) / width).key;
}

static void toolbar(sr_canvas *out, int y, int width, const kmaskedit *editor,
                    const kmask_ui_state *state)
{
    int cols = columns(width);
    kmaskedit_tool tool = kmaskedit_get_tool(editor);
    for (int i = 0; i < 2 * cols; i++) {
        control button = button_at(width, state->page, i);
        if (!button.key) continue;
        int left = (i % cols) * width / cols;
        int right = (i % cols + 1) * width / cols;
        int top = y + i / cols * 44;
        bool selected = (button.key == 'e' && state->erase) ||
            (!state->erase && ((button.key == 'b' && tool == KMASKEDIT_TOOL_BRUSH) ||
             (button.key == 'r' && tool == KMASKEDIT_TOOL_RECT) ||
             (button.key == 'w' && tool == KMASKEDIT_TOOL_WAND) ||
             (button.key == 'p' && tool == KMASKEDIT_TOOL_PICK)));
        int scale = width >= 1800 && sr_text_width(button.label, 2) < right-left-8 ? 2 : 1;
        sr_fill_rect(out, (float)(left+2), (float)(top+2), (float)(right-left-4), 40,
                     selected ? 0x0064bea0u : state->hover_key == button.key ?
                     0x00435c6bu : 0x00283b46u, 1.0f);
        sr_text(out, (float)((left+right-sr_text_width(button.label, scale))/2),
                (float)(top+22-8*scale), button.label,
                selected ? 0x000e2822u : 0x00edf5f4u, 1.0f, scale);
    }
}

void kmask_ui_status(
    sr_canvas *out,
    int y,
    int width,
    const kmaskedit *editor,
    const kmask_ui_state *state)
{
    const char *path = state != NULL ? state->path : NULL;
    const char *message = state != NULL ? state->message : NULL;
    const kmask *mask = kmaskedit_mask(editor);
    const uint8_t region = kmaskedit_get_region(editor);
    const char *name = mask != NULL ? kmask_region_name(mask, region) : NULL;
    char line[192];
    int cursor_x = 8;
    int cx = 0;
    int cy = 0;

    if (out == NULL || editor == NULL || state == NULL) {
        return;
    }
    sr_fill_rect(out, 0.0f, (float)y, (float)width,
                 (float)KMASK_UI_STATUS_HEIGHT, BAR_RGB, 1.0f);
    sr_fill_rect(out, 0.0f, (float)y, (float)width, 1.0f, BAR_EDGE_RGB, 1.0f);

    toolbar(out, y, width, editor, state);
    y += KMASK_UI_TOOLBAR_HEIGHT;

    /* A swatch, because a region number is not a colour and the colour is
     * what is actually on screen. */
    sr_fill_rect(out, (float)cursor_x, (float)(y + 9), 12.0f, 12.0f,
                 mask != NULL ? kmask_region_color(mask, region) : 0x00808080u,
                 1.0f);
    cursor_x += 18;

    (void)snprintf(line, sizeof(line), "%s  region %u%s%s  size %d  %.2fx",
                   state->erase ? "eraser" : tool_name(kmaskedit_get_tool(editor)), (unsigned)region,
                   (name != NULL && name[0] != '\0') ? " " : "",
                   (name != NULL && name[0] != '\0') ? name : "",
                   kmaskedit_get_brush(editor),
                   (double)kmaskedit_scale(editor));
    sr_text(out, (float)cursor_x, (float)(y + 6), line, TEXT_RGB, 1.0f, 1);
    cursor_x += sr_text_width(line, 1) + 16;

    if (kmaskedit_get_tool(editor) == KMASKEDIT_TOOL_WAND) {
        (void)snprintf(line, sizeof(line), "tol %d",
                       kmaskedit_get_wand_tolerance(editor));
        sr_text(out, (float)cursor_x, (float)(y + 6), line, DIM_RGB, 1.0f, 1);
        cursor_x += sr_text_width(line, 1) + 16;
    }
    {
        const char *baseline =
            mask != NULL ? kmask_region_attr(mask, region, "baseline") : NULL;

        if (baseline != NULL && baseline[0] != '\0') {
            (void)snprintf(line, sizeof(line), "base %s", baseline);
            sr_text(out, (float)cursor_x, (float)(y + 6), line, DIM_RGB, 1.0f,
                    1);
            cursor_x += sr_text_width(line, 1) + 16;
        }
    }
    if (state->rect_known) {
        const bool over = state->rect_cap > 0 &&
                          state->rect_count > (size_t)state->rect_cap;

        if (state->rect_cap > 0) {
            (void)snprintf(line, sizeof(line), "rects %zu/%d%s",
                           state->rect_count, state->rect_cap,
                           state->rect_stale ? "?" : "");
        } else {
            (void)snprintf(line, sizeof(line), "rects %zu%s",
                           state->rect_count, state->rect_stale ? "?" : "");
        }
        sr_text(out, (float)cursor_x, (float)(y + 6), line,
                over ? MARK_RGB : DIM_RGB, 1.0f, 1);
        cursor_x += sr_text_width(line, 1) + 16;
    }
    if (kmaskedit_hover_cell(editor, &cx, &cy)) {
        (void)snprintf(line, sizeof(line), "%d,%d", cx, cy);
        sr_text(out, (float)cursor_x, (float)(y + 6), line, DIM_RGB, 1.0f, 1);
    }

    (void)snprintf(line, sizeof(line), "%s%s", base_name(path),
                   kmaskedit_modified(editor) ? " *" : "");
    sr_text(out, (float)(width - sr_text_width(line, 1) - 8), (float)(y + 6),
            line, kmaskedit_modified(editor) ? MARK_RGB : DIM_RGB, 1.0f, 1);

    sr_text(out, 8.0f, (float)(y + 22),
            message != NULL && message[0] != '\0'
                ? message
                : "Drag to paint. Choose Size - or Size + to resize. More tools cycles pages.",
            message != NULL && message[0] != '\0' ? TEXT_RGB : DIM_RGB, 1.0f,
            1);
}

void kmask_ui_baselines(
    sr_canvas *out, const kmaskedit *editor, int width, int view_height)
{
    const kmask *mask = kmaskedit_mask(editor);
    const uint8_t active = kmaskedit_get_region(editor);

    if (out == NULL || mask == NULL) {
        return;
    }
    for (unsigned region = 1u; region <= KMASK_REGION_MAX; region++) {
        const char *value =
            kmask_region_attr(mask, (uint8_t)region, "baseline");
        const bool selected = region == active;
        char label[64];
        int y = 0;
        long source_y;
        char *end = NULL;

        if (value == NULL || value[0] == '\0') {
            continue;
        }
        source_y = strtol(value, &end, 10);
        if (end == value || *end != '\0') {
            continue;   /* somebody else's idea of a baseline */
        }
        kmaskedit_to_view(editor, 0, (int)source_y, NULL, &y);
        if (y < 0 || y >= view_height) {
            continue;
        }
        /* Dashed, so it reads as a marker rather than as something
         * painted into the mask. */
        sr_line(out, 0.0f, (float)y, (float)width, (float)y, 1.0f,
                selected ? 0x00FFFFFFu : kmask_region_color(mask,
                                                            (uint8_t)region),
                selected ? 0.95f : 0.5f, 6, 4);
        if (selected) {
            (void)snprintf(label, sizeof(label), "id%u base %ld", region,
                           source_y);
            sr_text_shadow(out, 6.0f, (float)(y - 18 < 0 ? y + 3 : y - 18),
                           label, TEXT_RGB, 1.0f, 1);
        }
    }
}

void kmask_ui_help(sr_canvas *out, int width, int height)
{
    static const char *const lines[] = {
        "drag            paint; right drag erases",
        "wheel           zoom at the pointer",
        "1-9             active region",
        "b r w p         brush, rectangle, wand, pick",
        "[ ]             brush size          , .  wand tolerance",
        "arrows / hjkl   pan                 + -  zoom",
        "f               fit to view         g    grid",
        "u / R           undo / redo         c    clear region",
        "n               recount the decomposition rectangles",
        "m               annotations: outlines, +labels, off",
        "B / x           set / clear this region's walk-behind baseline",
        "s               save                esc  cancel a stroke",
        "q               quit (twice if unsaved)"
    };
    const size_t count = sizeof(lines) / sizeof(lines[0]);
    const int line_height = 18;
    const int panel_h = (int)count * line_height + 28;
    int panel_w = 0;
    int x;
    int y;

    if (out == NULL) {
        return;
    }
    for (size_t i = 0u; i < count; i++) {
        const int line_w = sr_text_width(lines[i], 1);

        if (line_w > panel_w) {
            panel_w = line_w;
        }
    }
    panel_w += 32;
    x = (width - panel_w) / 2;
    y = (height - panel_h) / 2;
    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }

    sr_fill_rect(out, (float)x, (float)y, (float)panel_w, (float)panel_h,
                 PANEL_RGB, 0.92f);
    sr_stroke_rect(out, (float)x, (float)y, (float)panel_w, (float)panel_h,
                   1.0f, PANEL_EDGE_RGB, 1.0f);
    for (size_t i = 0u; i < count; i++) {
        sr_text(out, (float)(x + 16),
                (float)(y + 14 + (int)i * line_height), lines[i], TEXT_RGB,
                1.0f, 1);
    }
}
