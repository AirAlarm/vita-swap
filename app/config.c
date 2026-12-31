#include <stdio.h>
#include <string.h>
#include "config.h"

int config_add_kernel(const char *text, const char *plugin, char *out, size_t size)
{
    const char *insert = NULL;      /* just after the first *KERNEL line */
    const char *newline = "\n";
    int in_kernel = 0, n;

    for (const char *line = text; *line;) {
        size_t len = strcspn(line, "\n");
        const char *next = line + len + (line[len] == '\n'), *p = line;

        while (len && strchr(" \t\r", line[len - 1]))
            len--;
        while (p < line + len && (*p == ' ' || *p == '\t'))
            p++;
        len -= p - line;
        if (*p == '*' && len)
            in_kernel = len == 7 && memcmp(p, "*KERNEL", 7) == 0;
        if (in_kernel && len == strlen(plugin) && memcmp(p, plugin, len) == 0)
            return 0;
        if (in_kernel && insert == NULL) {
            insert = next;
            if (next - line >= 2 && next[-2] == '\r')
                newline = "\r\n";
        }
        line = next;
    }
    if (insert == NULL)
        return -1;
    n = snprintf(out, size, "%.*s%s%s%s%s", (int)(insert - text), text, insert[-1] == '\n' ? "" : newline,
                 plugin, newline, insert);
    return n < 0 || (size_t)n >= size ? -1 : 1;
}
