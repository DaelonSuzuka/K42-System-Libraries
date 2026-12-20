#include "logging.h"
#include "os/shell/shell_command_utils.h"
#include "serial_port.h"
#include "shell/shell_utils.h"
#include "system_time.h"
#include <ctype.h>
#include <stdbool.h>
#include <string.h>

#ifndef LOGGING_ENABLED

void logging_init(void) {}
void log_fix_shortnames(void) {}
void log_register__(const char *name, uint8_t *levelPtr) {}
void log_level_edit(uint8_t fileID, uint8_t level) {}
void set_log_level(const char *filename, uint8_t level) {}
void push_log_level(const char *filename, uint8_t level) {}
void pop_log_level(const char *filename) {}
void print_log_level(uint8_t level) {}
void print_log_header(uint8_t msgLevel, const char *file, int line) {}

#else

/* ************************************************************************** */

const char *level_names[] = {
    "SILENT", "FATAL", "ERROR", "WARN", "INFO", "DEBUG", "TRACE",
};

const char *level_colors[] = {
    "\033[1;37m", "\033[1;35m", "\033[1;31m", "\033[1;33m",
    "\033[1;32m", "\033[1;36m", "\033[1;34m",
};

log_database_t logDatabase;

log_features_t logFeatures = {true, true, true, true, true};

/* -------------------------------------------------------------------------- */

void logedit(int argc, char **argv);
void sh_log(int argc, char **argv);

void logging_init(void) {
    for (uint8_t i = 0; i < MAX_NUMBER_OF_FILES; i++) {
        logDatabase.file[i].name = NULL;
        logDatabase.file[i].levelPtr = NULL;
    }
    logDatabase.numberOfFiles = 0;

    shell_register_command(logedit, "logedit");
    shell_register_command(sh_log, "log");
}

static const char *short_name(const char *path) {
    const char *name = path;
    while (*path) {
        if (*path == '/' || *path == '\\') {
            name = path + 1;
        }
        path++;
    }
    return name;
}

#define NO_SAVED_LEVEL 0xFF
static uint8_t savedLevel[MAX_NUMBER_OF_FILES];

void log_register__(const char *name, uint8_t *levelPtr) {
    uint8_t id = logDatabase.numberOfFiles;
    if (id >= MAX_NUMBER_OF_FILES || !name || !*name || !levelPtr) {
        return;
    }
    for (uint8_t i = 0; i < id; i++) {
        if (!strcmp(name, logDatabase.file[i].name)) {
            return; // file is already registered
        }
    }

    logDatabase.file[id].name = name;
    logDatabase.file[id].shortName = short_name(name);
    logDatabase.file[id].levelPtr = levelPtr;
    savedLevel[id] = NO_SAVED_LEVEL;
    logDatabase.numberOfFiles++;
}

/* ************************************************************************** */

void log_level_edit(uint8_t fileID, uint8_t level) {
    if (fileID < logDatabase.numberOfFiles && level < NUMBER_OF_LOG_LEVELS) {
        *logDatabase.file[fileID].levelPtr = level;
    }
}

static int8_t find_source(const char *name);

void set_log_level(const char *filename, uint8_t level) {
    int8_t id = find_source(filename);
    if (id >= 0) {
        log_level_edit(id, level);
    }
}

static bool push_level(uint8_t id, uint8_t level) {
    if (level >= NUMBER_OF_LOG_LEVELS || savedLevel[id] != NO_SAVED_LEVEL) {
        return false;
    }
    savedLevel[id] = *logDatabase.file[id].levelPtr;
    log_level_edit(id, level);
    return true;
}

static bool pop_level(uint8_t id) {
    if (savedLevel[id] == NO_SAVED_LEVEL) {
        return false;
    }
    log_level_edit(id, savedLevel[id]);
    savedLevel[id] = NO_SAVED_LEVEL;
    return true;
}

void push_log_level(const char *filename, uint8_t level) {
    int8_t id = find_source(filename);
    if (id >= 0) {
        push_level(id, level);
    }
}

void pop_log_level(const char *filename) {
    int8_t id = find_source(filename);
    if (id >= 0) {
        pop_level(id);
    }
}

void print_log_level(uint8_t level) {
    if (level >= NUMBER_OF_LOG_LEVELS) {
        return;
    }
    printf("%s%-6s", level_colors[level], level_names[level]);
    reset_text_attributes();
}

/* -------------------------------------------------------------------------- */

void print_log_header(uint8_t msgLevel, const char *file, int line) {
    reset_text_attributes();
    if (!logFeatures.printHeader) {
        return;
    }

    if (logFeatures.printTimestamp) {
        printf("%lu ", (unsigned long)get_current_time());
    }

    if (logFeatures.printLogLevel) {
        print_log_level(msgLevel);
    }

    reset_text_attributes();

    if (logFeatures.printFileName) {
        if (logFeatures.useShortNames) {
            printf(" %s:%d: ", short_name(file), line);
        } else {
            printf(" %s:%d: ", file, line);
        }
    }

    reset_text_attributes();
}

/* ************************************************************************** */

#include "os/shell/shell.h"
#include "os/shell/shell_command_utils.h"
#include "os/shell/shell_keys.h"
#include "os/shell/shell_utils.h"

/* ************************************************************************** */

static uint8_t oldLogDatabase[MAX_NUMBER_OF_FILES];
static uint8_t newLogDatabase[MAX_NUMBER_OF_FILES];

/* -------------------------------------------------------------------------- */

static uint8_t selectedLine = 0;


#define COLUMN_NUMBER 7

void reprint_line(void) {
    term_cursor_home();
    term_cursor_right(COLUMN_NUMBER);
    print_log_level(newLogDatabase[selectedLine]);
    term_cursor_home();
    term_cursor_right(COLUMN_NUMBER);
}

/* -------------------------------------------------------------------------- */

// This should be the number of newlines printed by print_logedit_header()
#define HEADER_HEIGHT 5

void print_logedit_header(void) {
    println("-----------------------------------------------");
    printf("%d files are currently registered.\r\n", logDatabase.numberOfFiles);
    println("");
    if (logFeatures.useShortNames) {
        println(" #   | level  | file name");
    } else {
        println(" #   | level  | path/to/file");
    }
    println("-----------------------------------------------");
}

void print_managed_log_table(void) {
    for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
        printf(" #%-2d", (int)i);
        print(" | ");
        print_log_level(newLogDatabase[i]);
        print(" | ");
        if (logFeatures.useShortNames) {
            println(logDatabase.file[i].shortName);
        } else {
            println(logDatabase.file[i].name);
        }
    }
}

void print_logedit_footer(void) {
    println("-----------------------------------------------");
    for (uint8_t i = 0; i < NUMBER_OF_LOG_LEVELS; i++) {
        print_log_level(i);
        print(" ");
    }
    println("");
    println("-----------------------------------------------");

    // usage instructions
    //! These are disabled to help logedit fit on page in the terminal
    // println("press f5 to refresh list");
    // println("press ENTER to save and exit");
    // println("press ESC to exit without saving");
    // println("press ctrl+c to terminate logedit");
}

void draw_logedit(void) {
    // wipe the screen
    term_reset_screen();
    term_cursor_set(0, 0);

    // draw charts and graphs
    print_logedit_header();
    print_managed_log_table();
    print_logedit_footer();

    // set the cursor to the first log level
    term_cursor_set(0, 0);
    term_cursor_down(HEADER_HEIGHT);
    selectedLine = 0;

    // highlight the first line
    invert_text_attribute();
    reprint_line();
}

/* -------------------------------------------------------------------------- */

void up_one_line(void) {
    reprint_line();
    selectedLine--;
    term_cursor_up(1);
    invert_text_attribute();
    reprint_line();
}

void down_one_line(void) {
    reprint_line();
    selectedLine++;
    term_cursor_down(1);
    invert_text_attribute();
    reprint_line();
}

void increase_level(void) {
    newLogDatabase[selectedLine]++;
    invert_text_attribute();
    reprint_line();
}

void decrease_level(void) {
    newLogDatabase[selectedLine]--;
    invert_text_attribute();
    reprint_line();
}

int8_t logedit_keys(key_t key) {
    switch (key.key) {
    default:
        return 0;
    case UP:
        if (selectedLine > 0) {
            up_one_line();
        }
        return 0;
    case DOWN:
        if (selectedLine < logDatabase.numberOfFiles - 1) {
            down_one_line();
        }
        return 0;
    case LEFT:
        if (newLogDatabase[selectedLine] > 0) {
            decrease_level();
        }
        return 0;
    case RIGHT:
        if (newLogDatabase[selectedLine] < NUMBER_OF_LOG_LEVELS - 1) {
            increase_level();
        }
        return 0;
    case F1:
        logFeatures.printTimestamp = !logFeatures.printTimestamp;
        return 0;
    case F2:
        logFeatures.printLogLevel = !logFeatures.printLogLevel;
        return 0;
    case F3:
        logFeatures.printFileName = !logFeatures.printFileName;
        return 0;
    case F4:
        logFeatures.useShortNames = !logFeatures.useShortNames;
        draw_logedit();
        return 0;
    case F5:
        draw_logedit();
        return 0;
    case ENTER:
        for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
            *logDatabase.file[i].levelPtr = newLogDatabase[i];
        }
        return -1;
    case ESCAPE:
        for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
            *logDatabase.file[i].levelPtr = oldLogDatabase[i];
        }
        return -1;
    }
}

/* ************************************************************************** */

// loop - executed on every key press
// must have a return to indicate desire to terminate program
// if the correct state to do that comes about during the last keypress
int8_t logedit_callback(char currentChar) {
    if (currentChar == 3) { // The shell terminates the callback after Ctrl+C.
        key_t cancel = {ESCAPE, NONE};
        return logedit_keys(cancel);
    }
    if (iscntrl((unsigned char)currentChar)) {
        key_t key = identify_key(currentChar);
        return logedit_keys(key);
    }

    return 0;
}

/* ************************************************************************** */
// log — line-based log level control (companion to the logedit TUI)
//
//   log                    list all sources and current levels
//   log <src> <level>     set level for source (e.g. "log meter.c silent")
//   log push <src> <lvl>  save current level, set new
//   log pop <src>          restore saved level
//
// Level names are case-insensitive: silent fatal error warn info debug trace
// Source is the short file name (e.g. "meter.c", "radio.c").

static uint8_t parse_level(const char *s) {
    for (uint8_t i = 0; i < NUMBER_OF_LOG_LEVELS; i++) {
        // case-insensitive compare against level_names[i]
        const char *ref = level_names[i];
        uint8_t j = 0;
        while (s[j] && ref[j]) {
            if (tolower(s[j]) != tolower(ref[j])) {
                break;
            }
            j++;
        }
        if (s[j] == '\0' && ref[j] == '\0') {
            return i;
        }
    }
    return 0xFF; // not found
}

static int8_t find_source(const char *name) {
    if (!name) {
        return -1;
    }
    for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
        if (!strcmp(name, logDatabase.file[i].shortName)) {
            return (int8_t)i;
        }
    }
    return -1;
}

void sh_log(int argc, char **argv) {
    // log  →  list all
    if (argc == 1) {
        for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
            print_log_level(*logDatabase.file[i].levelPtr);
            printf("  %s\r\n", logDatabase.file[i].shortName);
        }
        return;
    }

    // log push <src> <level>
    if (argc == 4 && !strcmp(argv[1], "push")) {
        int8_t id = find_source(argv[2]);
        if (id < 0) {
            printf("unknown source: %s\r\n", argv[2]);
            return;
        }
        uint8_t lvl = parse_level(argv[3]);
        if (lvl == 0xFF) {
            printf("unknown level: %s\r\n", argv[3]);
            return;
        }
        if (!push_level(id, lvl)) {
            sh_println("level already pushed");
            return;
        }
        print_log_level(lvl);
        printf("  %s (pushed)\r\n", logDatabase.file[id].shortName);
        return;
    }

    // log pop <src>
    if (argc == 3 && !strcmp(argv[1], "pop")) {
        int8_t id = find_source(argv[2]);
        if (id < 0) {
            printf("unknown source: %s\r\n", argv[2]);
            return;
        }
        if (!pop_level(id)) {
            sh_println("no saved level");
            return;
        }
        print_log_level(*logDatabase.file[id].levelPtr);
        printf("  %s (popped)\r\n", logDatabase.file[id].shortName);
        return;
    }

    // log <src> <level>
    if (argc == 3) {
        int8_t id = find_source(argv[1]);
        if (id < 0) {
            printf("unknown source: %s\r\n", argv[1]);
            return;
        }
        uint8_t lvl = parse_level(argv[2]);
        if (lvl == 0xFF) {
            printf("unknown level: %s\r\n", argv[2]);
            return;
        }
        log_level_edit(id, lvl);
        print_log_level(lvl);
        printf("  %s\r\n", logDatabase.file[id].shortName);
        return;
    }

    sh_println("usage: log [push] <source> <level>  |  log pop <source>  |  log");
}
// setup
void logedit(int argc, char **argv) {
    if (!logDatabase.numberOfFiles) {
        sh_println("no log sources");
        return;
    }

    // Silence the live sources while editing a copy of their levels.
    for (uint8_t i = 0; i < logDatabase.numberOfFiles; i++) {
        oldLogDatabase[i] = *logDatabase.file[i].levelPtr;
        newLogDatabase[i] = oldLogDatabase[i];
        *logDatabase.file[i].levelPtr = L_SILENT;
    }

    term_hide_cursor();
    draw_logedit();

    shell_register_callback(logedit_callback);
}

#endif // #ifdef LOGGING_ENABLED