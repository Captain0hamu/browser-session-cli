#ifndef BSESS_TUI_INPUT_H
#define BSESS_TUI_INPUT_H

typedef struct {
    unsigned escape;
    double deadline;
} bs_tui_input;

typedef enum {
    BS_TUI_INPUT_NONE,
    BS_TUI_INPUT_KEY,
    BS_TUI_INPUT_PAGE_UP,
    BS_TUI_INPUT_PAGE_DOWN,
    BS_TUI_INPUT_CURSOR
} bs_tui_input_kind;

typedef struct {
    bs_tui_input_kind kind;
    unsigned char key;
} bs_tui_input_event;

/* Zero-initialize state. Feed queued bytes before checking expiry, even if the
 * caller was delayed. now is monotonic seconds; no clock or IO lives here. */
bs_tui_input_event bs_tui_input_byte(bs_tui_input *input, unsigned char value, double now);
bs_tui_input_event bs_tui_input_expire(bs_tui_input *input, double now);

#endif
