#define _XOPEN_SOURCE 700
#include "bsess_tui.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Fixed storage and bounded field scans keep rendering independent of payload size. */
typedef struct {
    char text[8192];
    size_t length;
    unsigned cells, limit;
    bool clipped;
} tui_line;

static void bytes(tui_line *line, const char *s, size_t n, unsigned cells)
{
    if (line->clipped)
        return;
    if (cells > line->limit - line->cells || n >= sizeof line->text - line->length) {
        line->clipped = true;
        return;
    }
    memcpy(line->text + line->length, s, n);
    line->length += n;
    line->cells += cells;
}

static void text_n(tui_line *line, const char *s, size_t maximum)
{
    if (!s)
        return;
    size_t i = 0;
    while (i < maximum && s[i] && !line->clipped) {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80                 ? 1
                   : c >= 0xc2 && c <= 0xdf ? 2
                   : c >= 0xe0 && c <= 0xef ? 3
                   : c >= 0xf0 && c <= 0xf4 ? 4
                                            : 0;
        uint32_t cp = n == 1 ? c : n ? (uint32_t)(c & (0x7fu >> n)) : 0;
        bool valid = n != 0 && n <= maximum - i;
        for (size_t j = 1; valid && j < n; ++j) {
            unsigned char next = (unsigned char)s[i + j];
            valid = next && (next & 0xc0) == 0x80;
            cp = (cp << 6) | (uint32_t)(next & 0x3f);
        }
        valid = valid && !(n == 3 && cp < 0x800) && !(n == 4 && cp < 0x10000) && cp <= 0x10ffff &&
                !(cp >= 0xd800 && cp <= 0xdfff);
        bool control = cp < 0x20 || (cp >= 0x7f && cp <= 0x9f) || cp == 0x061c ||
                       (cp >= 0x200b && cp <= 0x200f) || (cp >= 0x2028 && cp <= 0x202e) ||
                       (cp >= 0x2060 && cp <= 0x206f) || cp == 0xfeff;
        /* musl wcwidth accepts Unicode even in the single-byte C locale. */
        bool encodable = cp < 0x80 || MB_CUR_MAX > 1;
        int width = valid && !control && encodable ? wcwidth((wchar_t)cp) : -1;
        /* Zero-width marks are visible escapes, so they cannot alter UI chrome. */
        if (!valid || control || width <= 0) {
            char escaped[16];
            int count;
            if (!valid || cp < 0x100)
                count = snprintf(escaped, sizeof escaped, "\\x%02x", valid ? (unsigned)cp : c);
            else
                count = snprintf(escaped, sizeof escaped, "\\u%04x", (unsigned)cp);
            bytes(line, escaped, (size_t)count, (unsigned)count);
        } else {
            bytes(line, s + i, n, (unsigned)width);
        }
        i += valid ? n : 1;
    }
}

static void text(tui_line *line, const char *s)
{
    if (s) {
        size_t length = strnlen(s, 4097);
        text_n(line, s, length < 4096 ? length : 4096);
        if (length > 4096)
            line->clipped = true;
    }
}

static tui_line line_new(unsigned columns)
{
    /* Reserve one cell for a truncation marker, plus the terminal's right margin. */
    tui_line line = {.limit = columns > 2 ? columns - 2 : 0};
    return line;
}

static void draw(FILE *out, unsigned row, tui_line *line, bool color, bool selected)
{
    fprintf(out, "\033[%u;1H", row);
    if (color)
        fputs(selected ? "\033[1;38;5;141;48;5;53m" : "\033[1;38;5;135m", out);
    fwrite(line->text, 1, line->length, out);
    if (line->clipped)
        fputc('~', out);
    if (color)
        fputs("\033[0m", out);
}

static void label(FILE *out, unsigned row, unsigned columns, const char *s, bool color)
{
    tui_line line = line_new(columns);
    text(&line, s);
    draw(out, row, &line, color, false);
}

static void field(tui_line *line, json_t *record, const char *key)
{
    json_t *value = json_object_get(record, key);
    if (json_is_string(value)) {
        size_t length = json_string_length(value);
        text_n(line, json_string_value(value), length < 4096 ? length : 4096);
        if (length > 4096)
            line->clipped = true;
    } else if (json_is_integer(value)) {
        char number[32];
        snprintf(number, sizeof number, "%" JSON_INTEGER_FORMAT, json_integer_value(value));
        text(line, number);
    } else
        text(line, "-");
}

static void record_line(tui_line *line, const bs_tui_view *view, json_t *record, size_t index)
{
    text(line, index == view->selected ? "> " : "  ");
    if (view->screen == BS_TUI_TABS) {
        field(line, record, json_object_get(record, "ref") ? "ref" : "id");
        text(line, " | ");
        field(line, record, "context");
        text(line, " | ");
        field(line, record, "title");
        text(line, " | ");
        field(line, record, "url");
    } else {
        field(line, record, "id");
        text(line, " | ");
        if (json_object_get(record, "name")) {
            field(line, record, "name");
            text(line, " | ");
            field(line, record,
                  view->screen != BS_TUI_PROFILES && json_object_get(record, "description")
                      ? "description"
                      : "path");
        } else {
            field(line, record, "browser");
            text(line, " | ");
            field(line, record, "source");
        }
    }
}

void bs_tui_render(FILE *out, const bs_tui_view *view)
{
    if (!out || !view)
        return;
    unsigned columns = view->columns > 300 ? 300 : view->columns;
    unsigned rows = view->lines > 120 ? 120 : view->lines;
    fputs("\033[H\033[2J", out);
    if (!columns || !rows)
        return;
    if (columns <= 2) {
        fputc('q', out);
        return;
    }
    if (columns < 60 || rows < 16) {
        label(out, 1, columns, view->screen == BS_TUI_URL
                                  ? "Ctrl-C quit | Resize to at least 60x16"
                                  : "q quit | Resize to at least 60x16", view->color);
        if (rows > 1)
            label(out, 2, columns, BS_APP_NAME " TUI: terminal too small", false);
        return;
    }
    tui_line line = line_new(columns);
    /* The approved eye/stencil source is assets/brand/title.txt, not an SVG dump. */
    if (view->nerd_font) {
        text(&line, "[ ");
        /* Explicit opt-in glyph is one cell by Nerd Font convention. */
        bytes(&line, "\xef\x81\xae", 3, 1);
        text(&line, " ]  ");
    } else
        text(&line, "[ /<>\\ ]  ");
    text(&line, BS_APP_NAME "  >_");
    draw(out, 1, &line, view->color, false);
    label(out, 2, columns, "SCOPE FIRST / INSPECT / EXTRACT", false);
    line = line_new(columns);
    text(&line, "Browser: ");
    text(&line, view->browser ? view->browser : "unknown");
    text(&line, view->busy ? "  [working...]" : "  [idle]");
    draw(out, 3, &line, false, false);
    line = line_new(columns);
    text(&line, "Scope: ");
    text(&line, view->scope ? view->scope : "not selected");
    draw(out, 4, &line, false, false);
    const char *heading = view->screen == BS_TUI_BROWSERS   ? "Choose a browser"
                          : view->screen == BS_TUI_PROFILES ? "Profiles / managed instances"
                          : view->screen == BS_TUI_TABS     ? "Tabs: ref / context / title / URL"
                          : view->screen == BS_TUI_ACTIONS  ? "Choose extraction item"
                          : view->screen == BS_TUI_URL      ? "Enter URL scope"
                          : view->redacted                  ? "Result [REDACTED]"
                                                            : "Result [VALUES VISIBLE]";
    label(out, 5, columns, view->help ? "Help / key bindings" : heading, view->color);
    label(out, 6, columns, "----------------------------------------------------------", false);
    unsigned capacity = rows - 10;
    if (view->help) {
        static const char *const help[] = {
            "h / Left          Back (discard extracted values)",
            "j / Down | k / Up Move down / up / scroll result",
            "[/] horizontal | 0 reset (result only)",
            "l / Right / Enter Select / extraction items / details",
            "b browser (clear scope/values) | e extraction items",
            "r refresh | ? close help | q quit",
            "s session | c cookies | v values (result only)",
            "Values are redacted until explicitly requested.",
            "Extraction is not server authentication; no HTTP sent."};
        for (unsigned i = 0; i < capacity && i < sizeof help / sizeof help[0]; ++i)
            label(out, 7 + i, columns, help[i], false);
    } else if (view->screen == BS_TUI_URL) {
        line = line_new(columns);
        text(&line, "URL> ");
        text(&line, view->url_input ? view->url_input : "");
        draw(out, 7, &line, false, false);
        label(out, 8, columns, "HTTP/HTTPS only; saved Chrome tabs are not read.", false);
        label(out, 9, columns, "q/h/b and other printable keys enter text, not commands.", false);
    } else if (view->screen == BS_TUI_RESULT) {
        const char *cursor = view->result ? view->result
                                         : "No result. Use e to choose an extraction item.";
        for (size_t skip = 0; skip < view->result_scroll && *cursor; ++skip) {
            const char *next = strchr(cursor, '\n');
            cursor = next ? next + 1 : cursor + strlen(cursor);
        }
        for (unsigned i = 0; i < capacity && *cursor; ++i) {
            const char *end = strchr(cursor, '\n');
            size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
            size_t offset = view->result_column < length ? view->result_column : length;
            length -= offset;
            line = line_new(columns);
            if (view->result_column)
                text(&line, "< ");
            text_n(&line, cursor + offset, length < 4096 ? length : 4096);
            /* A line delimiter is layout, never user-controlled terminal output. */
            if (length > 4096)
                line.clipped = true;
            draw(out, 7 + i, &line, false, false);
            if (!end)
                break;
            cursor = end + 1;
        }
    } else {
        size_t count = json_array_size(view->records);
        if (!count)
            label(out, 7, columns,
                  view->busy ? "Loading metadata..." : "No records. r refresh | h back", false);
        for (unsigned i = 0; i < capacity && view->first < count && i < count - view->first; ++i) {
            size_t index = view->first + i;
            line = line_new(columns);
            record_line(&line, view, json_array_get(view->records, index), index);
            draw(out, 7 + i, &line, view->color && index == view->selected, true);
        }
    }
    line = line_new(columns);
    text(&line, view->busy ? "Working | " : "Status: ");
    text(&line, view->status ? view->status : "Ready");
    draw(out, rows - 3, &line, false, false);
    label(out, rows - 2, columns,
          view->screen == BS_TUI_URL ? "Enter validate | Esc cancel | Ctrl-C/D quit"
                                    : "h back | j/k move | l/Enter select | ? help | q quit", false);
    const char *footer = view->screen == BS_TUI_URL
                             ? "Backspace delete | Ctrl-U clear | 4096 bytes maximum"
                         : view->screen == BS_TUI_RESULT
                             ? "[/] horizontal | 0 reset | b browser | e items | u URL | v values"
                             : "u URL | b browser | e items | s session | c cookies | r refresh";
    label(out, rows - 1, columns, footer, false);
    label(out, rows, columns, "Candidates only; extraction is not authentication.", false);
}
