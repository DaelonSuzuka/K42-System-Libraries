/* Host regression: a function can supply the first field, or no fields at all. */
#include "json_print.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static char output[256];
static void capture(const char *text) {
    assert(strlen(output) + strlen(text) < sizeof output);
    strcat(output, text);
}

static uint16_t id = 41;
static int pending, calls;
static const json_node_t field[] = {
    {nKey, "message_id"}, {nU16, &id}, {nControl, "\e"},
};
static const json_node_t *optional_id(void) {
    calls++;
    if (!pending) return NULL;
    pending = 0;
    return field;
}
static node_function_t optional = {optional_id};
static float power = 1.25f;
static json_node_t reading[] = {
    {nKey, "rf"}, {nControl, "{"}, {nKey, "watts"}, {nFloat_p2, &power},
    {nControl, "}"}, {nControl, "\e"},
};
static const json_node_t update[] = {
    {nControl, "{"}, {nFunction, &optional}, {nNodeList, reading},
    {nFunction, &optional}, {nKey, "status"}, {nString, "ok"},
    {nFunction, &optional}, {nControl, "\e"},
};

static void check(const char *expected) {
    output[0] = '\0';
    calls = 0;
    json_print(capture, update);
    if (strcmp(output, expected)) fprintf(stderr, "Got: %s\n", output);
    assert(!strcmp(output, expected));
    assert(!pending && calls == 3);
}

int main(void) {
    pending = 1;
    check("{\"message_id\":41,\"rf\":{\"watts\":1.25},\"status\":\"ok\"}");
    power = 2.5f;
    check("{\"rf\":{\"watts\":2.50},\"status\":\"ok\"}");
    puts("Optional first, middle and final fields, nested lists and live float passed");
    return 0;
}
