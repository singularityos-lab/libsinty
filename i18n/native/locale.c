#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <libintl.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *native_text(const fdn_string *value)
{
    return strndup(value->data ? value->data : "", value->length);
}

static void copy_result(fdn_string *result, const char *value)
{
    fdn_string source = fdn_string_static(value, strlen(value));
    *result = foundation_runtime_string_copy(&source);
}

void sinty_i18n_gettext(const fdn_string *domain, const fdn_string *message,
                      fdn_string *result)
{
    char *name = native_text(domain);
    char *source = native_text(message);
    const char *translated = name && source ? dgettext(name, source) : NULL;
    if (translated)
        copy_result(result, translated);
    free(source);
    free(name);
}

void sinty_i18n_ngettext(const fdn_string *domain, const fdn_string *singular,
                       const fdn_string *plural, size_t count, fdn_string *result)
{
    char *name = native_text(domain);
    char *one = native_text(singular);
    char *many = native_text(plural);
    const char *translated = name && one && many ? dngettext(name, one, many, count) : NULL;
    if (translated)
        copy_result(result, translated);
    free(many);
    free(one);
    free(name);
}

int sinty_i18n_locale(int category, const fdn_string *name, int query,
                     fdn_string *result)
{
    char *requested = query ? NULL : native_text(name);
    if (!query && !requested)
        return 0;
    const char *chosen = setlocale(category, requested);
    if (chosen)
        copy_result(result, chosen);
    free(requested);
    return chosen != NULL;
}

void sinty_i18n_bind(const fdn_string *domain, const fdn_string *directory)
{
    char *name = native_text(domain);
    char *path = native_text(directory);
    if (name && path) {
        bindtextdomain(name, path);
        bind_textdomain_codeset(name, "UTF-8");
    }
    free(path);
    free(name);
}

void sinty_i18n_domain(const fdn_string *domain)
{
    char *name = native_text(domain);
    if (name)
        textdomain(name);
    free(name);
}

void sinty_i18n_general(double value, int precision, fdn_string *result)
{
    char *output = NULL;
    if (asprintf(&output, "%.*g", precision, value) < 0)
        return;
    copy_result(result, output);
    free(output);
}

void sinty_i18n_fixed(double value, int decimals, fdn_string *result)
{
    char *output = NULL;
    if (asprintf(&output, "%.*f", decimals, value) < 0)
        return;
    copy_result(result, output);
    free(output);
}

void sinty_i18n_exponent(double value, int decimals, fdn_string *result)
{
    char *output = NULL;
    if (asprintf(&output, "%.*e", decimals, value) < 0)
        return;
    copy_result(result, output);
    free(output);
}
