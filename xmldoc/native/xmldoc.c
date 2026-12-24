#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct node_abi node_abi;

typedef struct ns_abi {
    struct ns_abi *next;
    int type;
    const char *href;
    const char *prefix;
} ns_abi;

struct node_abi {
    void *private_data;
    int type;
    const char *name;
    node_abi *children;
    node_abi *last;
    node_abi *parent;
    node_abi *next;
    node_abi *prev;
    void *doc;
    ns_abi *ns;
    char *content;
    void *properties;
    ns_abi *ns_definitions;
};

typedef struct {
    int count;
    int capacity;
    node_abi **items;
} node_set_abi;

typedef struct {
    int type;
    node_set_abi *nodes;
    int truth;
    double number;
    char *text;
} xpath_object_abi;

extern void *xmlReadMemory(const char *, int, const char *, const char *, int);
extern void *htmlReadMemory(const char *, int, const char *, const char *, int);
extern void xmlUnlinkNode(node_abi *);
extern void xmlFreeNode(node_abi *);
extern void xmlFreeDoc(void *);
extern node_abi *xmlDocGetRootElement(const void *);
extern char *xmlNodeGetContent(const node_abi *);
extern char *xmlGetProp(const node_abi *, const char *);
extern char *xmlGetNsProp(const node_abi *, const char *, const char *);
extern void *xmlXPathNewContext(void *);
extern void xmlXPathFreeContext(void *);
extern xpath_object_abi *xmlXPathEvalExpression(const char *, void *);
extern void xmlXPathFreeObject(xpath_object_abi *);
extern void *xmlBufferCreate(void);
extern const char *xmlBufferContent(const void *);
extern void xmlBufferFree(void *);
extern int xmlNodeDump(void *, void *, node_abi *, int, int);
extern void (*xmlFree)(void *);

static node_abi *at(uint64_t node) {
    return (node_abi *)(uintptr_t)node;
}

static uint64_t address(const void *pointer) {
    return (uint64_t)(uintptr_t)pointer;
}

uint64_t sinty_xmldoc_read(const fdn_string *source, int32_t options) {
    if (source->length > INT32_MAX) return 0;
    return address(xmlReadMemory(source->data ? source->data : "", (int)source->length, NULL, NULL, options));
}

uint64_t sinty_xmldoc_read_raw(const void *data, uint64_t length, int32_t options) {
    if (data == NULL || length > INT32_MAX) return 0;
    return address(xmlReadMemory(data, (int)length, NULL, NULL, options));
}

uint64_t sinty_xmldoc_read_html(const fdn_string *source, int32_t options) {
    if (source->length > INT32_MAX) return 0;
    return address(htmlReadMemory(source->data ? source->data : "", (int)source->length, "", "UTF-8", options));
}

void sinty_xmldoc_remove(uint64_t node) {
    if (node == 0) return;
    xmlUnlinkNode(at(node));
    xmlFreeNode(at(node));
}

void sinty_xmldoc_free(uint64_t document) {
    if (document != 0) xmlFreeDoc((void *)(uintptr_t)document);
}

uint64_t sinty_xmldoc_root(uint64_t document) {
    return document == 0 ? 0 : address(xmlDocGetRootElement((void *)(uintptr_t)document));
}

int32_t sinty_xmldoc_kind(uint64_t node) {
    return node == 0 ? 0 : at(node)->type;
}

uint64_t sinty_xmldoc_step(uint64_t node, int32_t which) {
    if (node == 0) return 0;
    node_abi *n = at(node);
    switch (which) {
        case 0: return address(n->children);
        case 1: return address(n->next);
        case 2: return address(n->prev);
        case 3: return address(n->parent);
        case 4: return address(n->last);
        case 5: return n->type == 1 ? address(n->properties) : 0;
        default: return 0;
    }
}

static int32_t give(const char *value, fdn_string *result) {
    if (value == NULL) return 0;
    fdn_string source = fdn_string_static(value, strlen(value));
    *result = foundation_runtime_string_copy(&source);
    return 1;
}

static int32_t give_owned(char *value, fdn_string *result) {
    int32_t found = give(value, result);
    if (value != NULL) xmlFree(value);
    return found;
}

static char *native_text(const fdn_string *value) {
    return strndup(value->data ? value->data : "", value->length);
}

int32_t sinty_xmldoc_name(uint64_t node, fdn_string *result) {
    return node == 0 ? 0 : give(at(node)->name, result);
}

int32_t sinty_xmldoc_named(uint64_t node, const fdn_string *name) {
    if (node == 0 || at(node)->name == NULL) return 0;
    const char *own = at(node)->name;
    return strlen(own) == name->length && memcmp(own, name->data ? name->data : "", name->length) == 0;
}

int32_t sinty_xmldoc_ns(uint64_t node, int32_t which, fdn_string *result) {
    if (node == 0 || (at(node)->type != 1 && at(node)->type != 2) || at(node)->ns == NULL) return 0;
    return give(which == 0 ? at(node)->ns->href : at(node)->ns->prefix, result);
}

int32_t sinty_xmldoc_declaration(uint64_t node, int32_t index, fdn_string *prefix, fdn_string *href) {
    if (node == 0 || at(node)->type != 1) return 0;
    ns_abi *declared = at(node)->ns_definitions;
    while (declared != NULL && index-- > 0) declared = declared->next;
    if (declared == NULL) return 0;
    give(declared->prefix, prefix);
    give(declared->href, href);
    return 1;
}

int32_t sinty_xmldoc_dump(uint64_t node, int32_t level, int32_t format, fdn_string *result) {
    if (node == 0) return 0;
    void *buffer = xmlBufferCreate();
    if (buffer == NULL) return 0;
    int32_t written = xmlNodeDump(buffer, at(node)->doc, at(node), level, format);
    int32_t found = written >= 0 && give(xmlBufferContent(buffer), result);
    xmlBufferFree(buffer);
    return found;
}

int32_t sinty_xmldoc_own_text(uint64_t node, fdn_string *result) {
    if (node == 0 || (at(node)->type != 3 && at(node)->type != 4 && at(node)->type != 7 && at(node)->type != 8)) return 0;
    return give(at(node)->content, result);
}

int32_t sinty_xmldoc_content(uint64_t node, fdn_string *result) {
    return node == 0 ? 0 : give_owned(xmlNodeGetContent(at(node)), result);
}

int32_t sinty_xmldoc_prop(uint64_t node, const fdn_string *name, fdn_string *result) {
    if (node == 0) return 0;
    char *key = native_text(name);
    if (key == NULL) return 0;
    char *value = xmlGetProp(at(node), key);
    free(key);
    return give_owned(value, result);
}

int32_t sinty_xmldoc_ns_prop(uint64_t node, const fdn_string *name, const fdn_string *space, fdn_string *result) {
    if (node == 0) return 0;
    char *key = native_text(name);
    char *href = native_text(space);
    char *value = key != NULL && href != NULL ? xmlGetNsProp(at(node), key, href) : NULL;
    free(key);
    free(href);
    return give_owned(value, result);
}

uint64_t sinty_xmldoc_xpath_context(uint64_t document) {
    return document == 0 ? 0 : address(xmlXPathNewContext((void *)(uintptr_t)document));
}

void sinty_xmldoc_xpath_context_free(uint64_t context) {
    if (context != 0) xmlXPathFreeContext((void *)(uintptr_t)context);
}

uint64_t sinty_xmldoc_xpath_eval(uint64_t context, const fdn_string *expression) {
    if (context == 0) return 0;
    char *source = native_text(expression);
    if (source == NULL) return 0;
    void *object = xmlXPathEvalExpression(source, (void *)(uintptr_t)context);
    free(source);
    return address(object);
}

void sinty_xmldoc_xpath_free(uint64_t object) {
    if (object != 0) xmlXPathFreeObject((xpath_object_abi *)(uintptr_t)object);
}

int32_t sinty_xmldoc_xpath_kind(uint64_t object) {
    return object == 0 ? 0 : ((xpath_object_abi *)(uintptr_t)object)->type;
}

int32_t sinty_xmldoc_xpath_count(uint64_t object) {
    if (object == 0) return 0;
    node_set_abi *nodes = ((xpath_object_abi *)(uintptr_t)object)->nodes;
    return nodes == NULL ? 0 : nodes->count;
}

uint64_t sinty_xmldoc_xpath_node(uint64_t object, int32_t index) {
    if (index < 0 || index >= sinty_xmldoc_xpath_count(object)) return 0;
    return address(((xpath_object_abi *)(uintptr_t)object)->nodes->items[index]);
}

int32_t sinty_xmldoc_xpath_truth(uint64_t object) {
    return object == 0 ? 0 : ((xpath_object_abi *)(uintptr_t)object)->truth;
}

double sinty_xmldoc_xpath_number(uint64_t object) {
    return object == 0 ? 0 : ((xpath_object_abi *)(uintptr_t)object)->number;
}

int32_t sinty_xmldoc_xpath_text(uint64_t object, fdn_string *result) {
    return object == 0 ? 0 : give(((xpath_object_abi *)(uintptr_t)object)->text, result);
}
