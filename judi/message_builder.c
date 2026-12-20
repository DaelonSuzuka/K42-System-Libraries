#include "message_builder.h"
#include "json_node.h"
#include "json_print.h"
#include <stdint.h>
#include <string.h>

/* ************************************************************************** */
// special nodes, for use with the builder

const json_node_t endNode = {nControl, "\e"};
const json_node_t openBraceNode = {nControl, "{"};
const json_node_t closeBraceNode = {nControl, "}"};

/* ************************************************************************** */

typedef struct {
    json_node_t nodes[MESSAGE_LENGTH];
    uint8_t length;
} message_t;

static message_t message;

// clear the temporary message
void reset_message(void) {
    //
    memset(&message, 0, sizeof(message_t));
}

// add a single node to the temporary message
void add_node(const json_node_t node) {
    if (message.length < MESSAGE_LENGTH) {
        message.nodes[message.length++] = node;
    }
}

// add a list of nodes to the temporary message
void add_nodes(const json_node_t *nodes) {
    while (message.length < MESSAGE_LENGTH) {
        if (nodes->type == nControl && ((const char *)nodes->contents)[0] == '\e') {
            return;
        }
        add_node(*nodes++);
    }
}

// The terminator is a node too. Never print a partial, unterminated list.
void print_message(printer_t destination) {
    if (message.length < MESSAGE_LENGTH) {
        add_node(endNode);
        json_print(destination, message.nodes);
    }
    reset_message();
}
