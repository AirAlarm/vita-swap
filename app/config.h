#pragma once
#include <stddef.h>

/* Adds a plugin line under *KERNEL of a taiHEN config.txt. Returns 1 when it was
 * added, 0 when it is already there (out is not written), -1 when there is no
 * *KERNEL section or out is too small. */
int config_add_kernel(const char *text, const char *plugin, char *out, size_t size);
