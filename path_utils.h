#ifndef PATH_UTILS_H
#define PATH_UTILS_H

#include <stddef.h>

int is_safe_relative_path(const char *path);
int is_safe_path_component(const char *path);
int path_join_relative(char *out, size_t out_size,
                       const char *base, const char *relative);

#endif
