#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

char *g_ascii_formatd(char *buffer, int length, const char *format, double value);

const char *
sinty_charts_number(double value)
{
    static _Thread_local char formatted[48];
    static _Thread_local char result[48];
    g_ascii_formatd(formatted, sizeof formatted, "%.4g", value);
    size_t out = 0;
    for (size_t in = 0; formatted[in] != '\0' && out + 1 < sizeof result; in++) {
        char current = formatted[in];
        char next = formatted[in + 1];
        if (current == 'e' && (next == '+' || next == '-')) {
            result[out++] = 'E';
            result[out++] = next;
            in++;
            if (formatted[in + 1] == '0')
                in++;
            continue;
        }
        result[out++] = current;
    }
    result[out] = '\0';
    return result;
}

double g_ascii_strtod(const char *text, char **end);

const char *
sinty_charts_xml_number(double value)
{
    static _Thread_local char result[64];
    char *end = NULL;
    g_ascii_formatd(result, sizeof result, "%.15g", value);
    if (g_ascii_strtod(result, &end) != value)
        g_ascii_formatd(result, sizeof result, "%.17g", value);
    return result;
}

int
sinty_charts_parse_number(const char *text, double *value)
{
    char *end = NULL;
    errno = 0;
    *value = g_ascii_strtod(text, &end);
    if (end != text + strlen(text))
        return 0;
    return errno != ERANGE;
}

int
sinty_charts_int(const char *text)
{
    return atoi(text);
}

double
sinty_charts_double(const char *text)
{
    return g_ascii_strtod(text, NULL);
}

const char *
sinty_charts_scientific(double value)
{
    static _Thread_local char formatted[48];
    g_ascii_formatd(formatted, sizeof formatted, "%.2e", value);
    return formatted;
}
