#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct ns_abi {
    struct ns_abi *next;
    int type;
    const char *href;
    const char *prefix;
} ns_abi;

typedef struct {
    void *private_data;
    int type;
    const char *name;
    void *children;
    void *last;
    void *parent;
    void *next;
    void *prev;
    void *doc;
    ns_abi *ns;
} node_abi;

extern void *xmlNewDoc(const char *);
extern node_abi *xmlDocCopyNode(node_abi *, void *, int);
extern node_abi *xmlDocSetRootElement(void *, node_abi *);
extern void xmlFreeNode(node_abi *);
extern void xmlDocDumpMemory(void *, char **, int *);
extern ns_abi *xmlSearchNs(void *, node_abi *, const char *);
extern ns_abi *xmlNewNs(node_abi *, const char *, const char *);
extern void *xmlSetProp(node_abi *, const char *, const char *);
extern void *xmlSetNsProp(node_abi *, ns_abi *, const char *, const char *);
extern int xmlUnsetProp(node_abi *, const char *);
extern void (*xmlFree)(void *);

static node_abi *at(uint64_t node) {
    return (node_abi *)(uintptr_t)node;
}

static uint64_t address(const void *pointer) {
    return (uint64_t)(uintptr_t)pointer;
}

static char *native_text(const fdn_string *value) {
    return strndup(value->data ? value->data : "", value->length);
}

uint64_t sinty_xmldoc_new(const fdn_string *version) {
    char *text = native_text(version);
    if (text == NULL) return 0;
    void *document = xmlNewDoc(text);
    free(text);
    return address(document);
}

int32_t sinty_xmldoc_write(uint64_t document, fdn_string *result) {
    char *data = NULL;
    int size = 0;
    if (document == 0) return 0;
    xmlDocDumpMemory((void *)(uintptr_t)document, &data, &size);
    if (data == NULL) return 0;
    fdn_string source = fdn_string_static(data, (size_t)size);
    *result = foundation_runtime_string_copy(&source);
    xmlFree(data);
    return 1;
}

/* Copies a node into another document and makes it the root there. */
uint64_t sinty_xmldoc_copy_root(uint64_t document, uint64_t node) {
    if (document == 0 || node == 0) return 0;
    void *target = (void *)(uintptr_t)document;
    node_abi *copy = xmlDocCopyNode(at(node), target, 1);
    if (copy == NULL) return 0;
    node_abi *old = xmlDocSetRootElement(target, copy);
    if (old != NULL) xmlFreeNode(old);
    return address(copy);
}

int32_t sinty_xmldoc_find_ns(uint64_t node, const fdn_string *prefix, fdn_string *href) {
    if (node == 0 || at(node)->doc == NULL) return 0;
    char *text = native_text(prefix);
    if (text == NULL) return 0;
    ns_abi *found = xmlSearchNs(at(node)->doc, at(node), text);
    free(text);
    if (found == NULL) return 0;
    if (found->href != NULL) {
        fdn_string source = fdn_string_static(found->href, strlen(found->href));
        *href = foundation_runtime_string_copy(&source);
    }
    return found->href != NULL ? 2 : 1;
}

void sinty_xmldoc_declare(uint64_t node, const fdn_string *href, const fdn_string *prefix) {
    if (node == 0) return;
    char *space = native_text(href);
    char *text = native_text(prefix);
    if (space != NULL && text != NULL) xmlNewNs(at(node), space, text);
    free(space);
    free(text);
}

/* Sets an attribute; from gives the namespace, when it is an attribute of the same document that has one. */
void sinty_xmldoc_set_prop(uint64_t node, uint64_t from, const fdn_string *name, const fdn_string *value) {
    if (node == 0) return;
    char *key = native_text(name);
    char *text = native_text(value);
    if (key != NULL && text != NULL) {
        if (from != 0) xmlSetNsProp(at(node), at(from)->ns, key, text);
        else xmlSetProp(at(node), key, text);
    }
    free(key);
    free(text);
}

int32_t sinty_xmldoc_unset_prop(uint64_t node, const fdn_string *name) {
    if (node == 0) return -1;
    char *key = native_text(name);
    if (key == NULL) return -1;
    int result = xmlUnsetProp(at(node), key);
    free(key);
    return result;
}
