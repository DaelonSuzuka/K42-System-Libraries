#ifdef USB_ENABLED

#define JSMN_STATIC
#define JSMN_PARENT_LINKS
#include "os/json/jsmn.h"

#include "judi.h"

#include "os/json/json_print.h"
#include "os/judi/hash.h"
#include "os/judi/judi_messages.h"
#include "os/judi/message_builder.h"
#include "os/judi/message_id.h"
#include "os/logging.h"
#include "os/serial_port.h"
#include "os/usb_port.h"
#include "peripherals/uart.h"
#include "usb/messages.h"
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */

#define NUMBER_OF_BUFFERS 1

static json_buffer_t buffer[NUMBER_OF_BUFFERS];
static uint8_t active = 0;

void reset_json_buffer(json_buffer_t *buffer) {
    memset(buffer, 0, sizeof(json_buffer_t)); //
}

void reset_all_json_buffers(void) {
    for (int i = 0; i < NUMBER_OF_BUFFERS; i++) {
        reset_json_buffer(&buffer[i]);
    }
}

void swap_active_buffer(void) {
    // switch to the next buffer
    active++;
    if (active == NUMBER_OF_BUFFERS) {
        active = 0;
    }

    // wipe the new buffer before using it
    reset_json_buffer(&buffer[active]);
}

/* ************************************************************************** */

static responder_t response_function = NULL;

void judi_init(responder_t responder) {
    // stash the responder for later
    response_function = responder;

    judi_reset();
    log_register();
}

void judi_reset(void) {
    active = 0;
    reset_all_json_buffers();
    reset_message();
    set_message_id(0);
    set_need_to_send(false);
}

bool judi_is_recieving(void) {
    if (buffer[active].depth > 0) {
        return true;
    }
    return false;
}

/* -------------------------------------------------------------------------- */

uint8_t find_key(json_buffer_t *buf, int8_t obj, int8_t hash) {
    uint8_t index = 0;

    for (uint8_t i = 0; i + 1 < buf->tokensParsed; i++) {
        if (PARENT(i) == obj && PARENT(i + 1) == i) {
            if (HASH(i) == hash) {
                index = i;
                break;
            }
        }
    }
    return index;
}

/* ************************************************************************** */

#define MESSAGE_MAXIMUM_TIME 100
#define MESSAGE_TIMEOUT_WINDOW 100

static void insert_character(json_buffer_t *buf, char currentChar) {
    if (!buf->depth) {
        if (currentChar != '{') {
            return;
        }
        LOG_INFO({ println("Message start"); });
        buf->messageStartTime = get_current_time();
    }
    buf->lastCharacterTime = get_current_time();
    if (time_since(buf->messageStartTime) > MESSAGE_MAXIMUM_TIME) {
        buf->timedout = true;
    }

    // Keep tracking the outer braces on overflow: a nested object still
    // belongs to this message. Reserve the final byte for the terminator.
    if (buf->length < JSON_BUFFER_SIZE - 1) {
        buf->data[buf->length++] = currentChar;
    } else {
        buf->discard = true;
    }
    if (buf->escaped) {
        buf->escaped = false;
    } else if (buf->inString && currentChar == '\\') {
        buf->escaped = true;
    } else if (currentChar == '"') {
        buf->inString = !buf->inString;
    } else if (!buf->inString) {
        if (currentChar == '{') {
            buf->depth++;
        } else if (currentChar == '}') {
            buf->depth--;
        }
    }
}

/* -------------------------------------------------------------------------- */

static bool preprocess(json_buffer_t *buf) {
    jsmn_parser parser;
    jsmn_init(&parser);

    // tokenize the buffer
    buf->tokensParsed = jsmn_parse(&parser, buf->data, buf->length, buf->tokens, MAX_TOKENS);
    if (buf->tokensParsed <= 0 || TYPE(0) != JSMN_OBJECT) {
        return false;
    }

    // terminate each token in the original string
    for (uint8_t i = 0; i < buf->tokensParsed; i++) {
        buf->data[buf->tokens[i].end] = 0;
    }

    // hash the tokens
    for (uint8_t i = 0; i < buf->tokensParsed; i++) {
        buf->tokens[i].hash = buf->tokens[i].type;

        if (buf->tokens[i].type == JSMN_STRING) {
            int hash = compute_hash(TOKEN(i));

            if (hash != -1) {
                buf->tokens[i].hash = hash;
            }
        }
    }

    grab_message_id(buf);
    return true;
}

/* ************************************************************************** */

bool judi_update(char currentChar) {
    // Measure a stall only when the UART actually reports idle. A blocking
    // panel action can leave a complete message queued for longer than 100 ms.
    if (!currentChar && buffer[active].depth &&
        time_since(buffer[active].lastCharacterTime) > MESSAGE_TIMEOUT_WINDOW) {
        reset_json_buffer(&buffer[active]);
    }
    if (!isprint((unsigned char)currentChar)) {
        return false;
    }

    insert_character(&buffer[active], currentChar);

    //
    if (buffer[active].length == 0) {
        return false;
    }

    // These conditions mean we've reached the end of a JSON object
    if ((buffer[active].length > 0) && (buffer[active].depth == 0)) {
        if (buffer[active].discard) {
            swap_active_buffer();
            return true;
        }
        // add terminating null, after closing brace
        buffer[active].data[buffer[active].length] = 0;

        system_time_t time;

        LOG_INFO({
            print("Message complete in ");
            time = time_since(buffer[active].messageStartTime);
            printf("%lu mS\r\n", time);
        });
        LOG_DEBUG({
            print("Message: [");
            print(buffer[active].data);
            println("]");
        });

        if (!preprocess(&buffer[active])) {
            swap_active_buffer();
            return true;
        }
        LOG_INFO({
            print("Preprocessing completed in: ");
            time = time_since(buffer[active].messageStartTime);
            printf("%lu mS\r\n", time);
        });

        if (response_function) {
            response_function(&buffer[active]);
        }
        LOG_INFO({
            print("Response completed in: ");
            time = time_since(buffer[active].messageStartTime);
            printf("%lu mS\r\n", time);
        });

        swap_active_buffer();
    }

    return true;
}

#endif