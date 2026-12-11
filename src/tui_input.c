#include "bsess_tui_input.h"

bs_tui_input_event bs_tui_input_byte(bs_tui_input *input, unsigned char value, double now)
{
    if (input->escape) {
        if (input->escape == 1 && (value == '[' || value == 'O')) {
            input->escape = 2;
            input->deadline = now + 0.15;
            return (bs_tui_input_event){0};
        }
        if (input->escape == 2 && (value == '5' || value == '6')) {
            input->escape = value == '5' ? 3u : 4u;
            input->deadline = now + 0.15;
            return (bs_tui_input_event){0};
        }
        unsigned escape = input->escape;
        *input = (bs_tui_input){0};
        if ((escape == 3 || escape == 4) && value == '~')
            return (bs_tui_input_event){.kind = escape == 3 ? BS_TUI_INPUT_PAGE_UP
                                                            : BS_TUI_INPUT_PAGE_DOWN};
        if (escape == 2 && value >= 'A' && value <= 'D') {
            static const unsigned char keys[] = {'k', 'j', 'l', 'h'};
            return (bs_tui_input_event){BS_TUI_INPUT_CURSOR, keys[value - 'A']};
        }
    }
    if (value == 27) {
        input->escape = 1;
        input->deadline = now + 0.15;
        return (bs_tui_input_event){0};
    }
    return (bs_tui_input_event){BS_TUI_INPUT_KEY, value};
}

bs_tui_input_event bs_tui_input_expire(bs_tui_input *input, double now)
{
    if (input->escape && now >= input->deadline) {
        *input = (bs_tui_input){0};
        return (bs_tui_input_event){BS_TUI_INPUT_KEY, 27};
    }
    return (bs_tui_input_event){0};
}
