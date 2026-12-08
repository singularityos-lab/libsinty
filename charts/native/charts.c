#include <stddef.h>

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
