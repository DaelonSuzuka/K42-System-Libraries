/*
 * Host unit tests for shell line editing.
 *
 *   make test
 *
 * Terminal output is discarded; the tests check the line buffer only.
 */

#include "shell_cursor.h"
#include "shell.h"
#include <stdio.h>
#include <string.h>

shell_line_t shell;

void sh_print(const char *string) { (void)string; }
void sh_println(const char *string) { (void)string; }

static int failures = 0;

static void expect_line(const char *label, const shell_line_t *line,
                        const char *text, uint8_t cursor) {
    uint8_t length = (uint8_t)strlen(text);
    if (strcmp(line->buffer, text) || line->length != length ||
        line->cursor != cursor) {
        printf("FAIL  %s: got \"%s\" len %u cur %u, want \"%s\" len %u cur %u\n",
               label, line->buffer, line->length, line->cursor, text, length,
               cursor);
        failures++;
    } else {
        printf("ok    %s\n", label);
    }
}

static void type(const char *text) {
    while (*text) {
        insert_char_at_cursor(&shell, *text++);
    }
}

int main(void) {
    memset(&shell, 0, sizeof shell);
    type("tune");
    expect_line("append", &shell, "tune", 4);

    move_cursor_to(&shell, 0);
    type("x");
    expect_line("insert at column 0", &shell, "xtune", 1);

    move_cursor_to(&shell, 3);
    type("-");
    expect_line("insert mid-line", &shell, "xtu-ne", 4);

    move_cursor_to(&shell, 0);
    remove_char_at_cursor(&shell);
    expect_line("delete at column 0", &shell, "tu-ne", 0);

    memset(&shell, 0, sizeof shell);
    for (int i = 0; i < SHELL_MAX_LENGTH; i++) {
        move_cursor_to(&shell, 0);
        insert_char_at_cursor(&shell, 'a');
    }
    if (shell.length != SHELL_MAX_LENGTH - SHELL_PROMPT_LENGTH ||
        shell.buffer[shell.length] != '\0') {
        printf("FAIL  fill from column 0: len %u\n", shell.length);
        failures++;
    } else {
        printf("ok    fill from column 0 stops at capacity\n");
    }

    return failures != 0;
}
