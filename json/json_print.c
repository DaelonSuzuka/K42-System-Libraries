#include "json_print.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* ************************************************************************** */

/*  This is a pointer to the printer function that was passed as the first
    argument to json_print(). This could have been passed down the call tree as
    an argument, and some people probably would have preferred that, but since
    evaluate_node_list() can end up being called recursively AND the value of
    out can't change in the middle of that, I think it makes more sense to pull
    this out to file scope to help limit stack growth.

    typedef void (*printer_t)(const char *);

*/

static void dummy_print(const char *string) {
    // this body left intentionally blank
}

static printer_t out = &dummy_print;

/* ************************************************************************** */

/*  JSON strings must be surrounded by double-quotes, and since double-quotes
    inside string literals have to be escaped, we'll provide a function that
    does it for you.
*/
static void print_json_string(char *string) {
    out("\"");
    out(string);
    out("\"");
}

/* -------------------------------------------------------------------------- */

static void evaluate_node_list(const json_node_t *nodeList); // forward dec

/*  Any non-control node is evaluated here.

    A node has two elements: a type and a void pointer to its contents.

    Evaluating a node involves looking at the type of that node, performing the
    relevant typecast on the contents pointer, converting those contents into a
    string, and then printing it.

    The conversion to string is done using sprintf instead of printf(), because
    printf() has a fixed destination of whatever putc() goes. Since the output
    of json_print() is retargetable, we format with sprintf(), but the result in
    a local char buffer, and then print that char buffer using the function
    pointer that was given to json_print() and copied into 'out'.
*/

/* Put the comma BEFORE the next key, not after the previous value. We
   don't know whether a function will supply any keys until we call it.
   An opening brace starts a fresh object; a closing brace is itself a
   completed value in the enclosing object. No per-level stack needed. */
static bool needComma;

static void evaluate_node(const json_node_t *node) {
    char buffer[50] = {0};

    switch (node->type) {
    case nNodeList:
        evaluate_node_list((const json_node_t *)node->contents);
        return;
    case nFunction: {
        const json_node_t *fields = ((const node_function_t *)node->contents)->ptr();
        if (fields) {
            evaluate_node_list(fields);
        }
        return;
    }
    case nKey:
        if (needComma) {
            out(",");
        }
        needComma = true;
        print_json_string((char *)node->contents);
        out(":");
        return;
    case nString:
        print_json_string((char *)node->contents);
        return;
    case nFloat:
        sprintf(&buffer[0], "%f", *(float *)node->contents);
        out(buffer);
        return;
    case nFloat_p2:
        sprintf(&buffer[0], "%.2f", *(float *)node->contents);
        out(buffer);
        return;
    case nU8:
        sprintf(&buffer[0], "%u", (unsigned)*(uint8_t *)node->contents);
        out(buffer);
        return;
    case nU16:
        sprintf(&buffer[0], "%u", (unsigned)*(uint16_t *)node->contents);
        out(buffer);
        return;
    case nU32:
        sprintf(&buffer[0], "%lu", (unsigned long)*(uint32_t *)node->contents);
        out(buffer);
        return;
    case nS8:
        sprintf(&buffer[0], "%d", *(int8_t *)node->contents);
        out(buffer);
        return;
    case nS16:
        sprintf(&buffer[0], "%d", *(int16_t *)node->contents);
        out(buffer);
        return;
    case nS32:
        sprintf(&buffer[0], "%ld", (long)*(int32_t *)node->contents);
        out(buffer);
        return;
    case nNull:
        out("null");
        return;
    default: // type not supported
        out("null");
        return;
    }
}

/* -------------------------------------------------------------------------- */

/*  braceDepth:

    JSON objects are delimited by curly braces: '{' and '}'. It's REQUIRED for
    these braces to match. To help make this easier, evaluate_node_list() keeps
    track of every curly brace it prints. This has two major behavioral
    consequences:

    1)  Printing a '}' that matches against the very first opening brace means
        that this JSON object MUST be over. Therefore, if that happens, we'll
        print the brace and return. If there were still nodes in the list, then
        the JSON object was defined improperly.

    2)  Encountering a control node containing "\e" means that we've hit the end
        of the node list we're evaluating and should return. Assuming a simple
        node list(a list without any nNodeList nodes), hitting "\e" implies that
        we're completely done and should return. However, if there are still
        unmatched open braces, we haven't produced valid JSON output. Therefore,
        before returning, we'll print close braces until we've balanced all the
        open braces.
*/
static uint8_t braceDepth = 0;

/*  recursionCount:

    In the description of braceDepth(see above), we learned about how
    evaluate_node_list() adds missing close braces when it hits the end of a
    node list(eg, a control node containing "\e"). There's a big problem with
    this: a node list can have a reference to another node list!

    This is an important feature for writing the definitions of JSON objects, so
    you can factor out common sections of related JSON objects, or just to break
    a big definition into smaller, easier to read pieces.

    This presents a problem when evaluating a list, because now you need to know
    whether you're looking at the 'parent' list or a 'child' list before you
    can decide what you to do when you hit "\e".

    One solution I tried was adding another control node symbol, so parent lists
    would end with "\e" and child lists would end with "\b". This was a bad
    solution because it made it harder to write object definitions, and it meant
    you had to decide up front whether a list could be included in another list.

    Instead, if we increment recursionCount at the beginning of every node list,
    whether it's the parent or the child, and we decrement it every time we
    evaluate a "\e" node, we'll know the difference between the end of a parent
    list and the end of a child list.

    Now, we can control the previously described brace matching feature and only
    do it when we're at the end of the starting(parent) node list.
*/
static uint8_t recursionCount = 0;

/*  evaluate_node_list() builds a JSON string by iterating through an array of
    json_node_t's.

    This function handles control nodes and keeping track of the structure of
    the JSON object we're printing, and delegates most of the formatting and
    printing to evaluate_node().

    ! evaluate_node_list() can be called recursively !
    One of the features of the nodal JSON definition is the ability to reference
    other lists of nodes. There's a special node type that indicates this and
    contains a pointer to the list to be included. When evaluate_node() hits one
    of these special nodes, it will call evaluate_node_list() and pass it a
    pointer to the included list.

    ! This function provides NO PROTECTION against circular inclusion. !
    If listA includes listB, and listB includes listA, these fucntions will
    follow the trail until the system overflows its stack and (hopefully)
    triggers a RESET. It's your responsibility to make sure your JSON node lists
    aren't dangerous.
*/
static void evaluate_node_list(const json_node_t *list) {
    const json_node_t *currentNode;

    recursionCount++;

    while (1) {
        currentNode = list++;

        if (currentNode->type == nControl) {
            char controlChar = ((const char *)currentNode->contents)[0];
            switch (controlChar) {
            case '{':
                needComma = false;
                braceDepth++;
                out("{");
                break;
            case '}':
                needComma = true;
                braceDepth--;
                out("}");
                if (braceDepth == 0) {
                    return;
                }
                break;
            case '\e':
                recursionCount--;
                if (recursionCount == 0) {
                    while (braceDepth) {
                        braceDepth--;
                        out("}");
                    }
                }
                return;
            }
        } else {
            evaluate_node(currentNode);
        }
    }
}

/* -------------------------------------------------------------------------- */

/*  A JSON object is printed by stepping through its definition one node at a
    time until we're done. Each node is evaluated one by one and its contents
    converted to a string and passed to the printing function defined as
    'destination'.
*/
void json_print(printer_t destination, const json_node_t *nodeList) {
    // copy the destination pointer to a static variable, so we don't have to
    // keep passing it down the stack
    out = destination;

    // Reset the internal state used to keep track of the JSON structure
    needComma = false;
    braceDepth = 0;
    recursionCount = 0;

    //
    evaluate_node_list(nodeList);
}

/* ************************************************************************** */
