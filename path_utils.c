#include "path_utils.h"

#include <stdio.h>
#include <string.h>

int is_safe_relative_path(const char *path) {
    if (!path || !*path || path[0] == '/' || path[0] == '\\') return 0;

    const char *component = path;
    for (const unsigned char *p = (const unsigned char *)path; ; p++) {
        if (*p == '\\' || *p == ':' ||
            (*p != '\0' && (*p < 0x20 || *p == 0x7f))) return 0;
        if (*p == '/' || *p == '\0') {
            size_t length = (size_t)((const char *)p - component);
            if (length == 0 ||
                (length == 1 && component[0] == '.') ||
                (length == 2 && component[0] == '.' && component[1] == '.'))
                return 0;
            if (*p == '\0') break;
            component = (const char *)p + 1;
        }
    }
    return 1;
}

int is_safe_path_component(const char *path) {
    return is_safe_relative_path(path) && strchr(path, '/') == NULL;
}

int path_join_relative(char *out, size_t out_size,
                       const char *base, const char *relative) {
    if (!out || !out_size || !base || !is_safe_relative_path(relative))
        return -1;

    int written = snprintf(out, out_size, "%s/%s", base, relative);
    if (written < 0 || (size_t)written >= out_size) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}
