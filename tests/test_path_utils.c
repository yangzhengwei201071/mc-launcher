#include "path_utils.h"

#include <assert.h>
#include <string.h>

int main(void) {
    char joined[64];

    assert(is_safe_relative_path("com/mojang/library.jar"));
    assert(is_safe_path_component("1.20.4"));
    assert(!is_safe_path_component("versions/1.20.4"));
    assert(!is_safe_relative_path("../outside"));
    assert(!is_safe_relative_path("com/../../outside"));
    assert(!is_safe_relative_path("/absolute/path"));
    assert(!is_safe_relative_path("C:/outside"));
    assert(!is_safe_relative_path("com\\outside"));
    assert(!is_safe_relative_path("com//outside"));
    assert(!is_safe_relative_path("com/"));
    assert(!is_safe_relative_path("."));
    assert(!is_safe_relative_path(".."));
    assert(!is_safe_path_component("../outside"));

    assert(path_join_relative(joined, sizeof(joined), "/game/libraries",
                              "com/mojang/library.jar") == 0);
    assert(strcmp(joined, "/game/libraries/com/mojang/library.jar") == 0);
    assert(path_join_relative(joined, sizeof(joined), "/game/libraries",
                              "../outside") != 0);
    assert(path_join_relative(joined, 8, "/game/libraries",
                              "library.jar") != 0);
    return 0;
}
