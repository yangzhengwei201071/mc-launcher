/* launch.c */
#include "launch.h"
#include "json_util.h"
#include "download.h"
#include "natives.h"
#include "path_utils.h"

#include <cjson/cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#define access _access
#define mkdir(path, mode) _mkdir(path)
#ifndef F_OK
#define F_OK 0
#endif
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <limits.h>
#include <sys/stat.h> /*mkdir*/

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#ifndef _WIN32
extern char **environ;
#endif

/* ---------- 简单的字符串向量 ---------- */
typedef struct {
    char **items;
    size_t len;
    size_t cap;
} StrVec;

static void sv_init(StrVec *v) { v->items = NULL; v->len = 0; v->cap = 0; }

static void sv_push(StrVec *v, const char *s) {
    if (v->len + 1 >= v->cap) {
        v->cap = v->cap ? v->cap * 2 : 16;
        v->items = realloc(v->items, v->cap * sizeof(char *));
    }
    v->items[v->len++] = strdup(s);
    v->items[v->len] = NULL;
}

static void sv_free(StrVec *v) {
    for (size_t i = 0; i < v->len; i++) free(v->items[i]);
    free(v->items);
}

/* ---------- 占位符替换 ---------- */
static char *subst(const char *src, const char *placeholder, const char *value) {
    const char *pos = strstr(src, placeholder);
    if (!pos) return strdup(src);

    size_t plen = strlen(placeholder);
    size_t vlen = strlen(value);
    size_t new_len = strlen(src) - plen + vlen;

    char *out = malloc(new_len + 1);
    size_t prefix = (size_t)(pos - src);
    memcpy(out, src, prefix);
    memcpy(out + prefix, value, vlen);
    strcpy(out + prefix + vlen, pos + plen);
    return out;
}

/* 对单个参数字符串依次替换多个占位符 */
static char *subst_all(const char *src,
                       const char *player, const char *version_id,
                       const char *game_dir, const char *assets_dir,
                       const char *natives_dir, const char *classpath) {
    char *s = strdup(src);
    char *tmp;

    #define REPLACE(ph, val) do { \
        tmp = subst(s, ph, val); free(s); s = tmp; \
    } while (0)

    REPLACE("${auth_player_name}", player);
    REPLACE("${version_name}", version_id);
    REPLACE("${game_directory}", game_dir);
    REPLACE("${assets_root}", assets_dir);
    REPLACE("${natives_directory}", natives_dir);
    REPLACE("${classpath}", classpath);
    REPLACE("${auth_uuid}", "00000000-0000-0000-0000-000000000000");
    REPLACE("${auth_access_token}", "0");
    REPLACE("${user_type}", "legacy");
    REPLACE("${version_type}", "release");

    #undef REPLACE
    return s;
}

/* 从 arguments 数组中收集参数，处理 rules */
static void collect_arguments(cJSON *args_array, const char *os,
                              const char *player, const char *version_id,
                              const char *game_dir, const char *assets_dir,
                              const char *natives_dir, const char *classpath,
                              StrVec *out) {
    int n = cJSON_GetArraySize(args_array);
    for (int i = 0; i < n; i++) {
        cJSON *item = cJSON_GetArrayItem(args_array, i);
        if (cJSON_IsString(item)) {
            char *s = subst_all(item->valuestring, player, version_id,
                                game_dir, assets_dir, natives_dir, classpath);
            sv_push(out, s);
            free(s);
        } else if (cJSON_IsObject(item)) {
            if (!rules_allow(item, os)) continue;
            cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "value");
            if (cJSON_IsString(value)) {
                char *s = subst_all(value->valuestring, player, version_id,
                                    game_dir, assets_dir, natives_dir, classpath);
                sv_push(out, s);
                free(s);
            } else if (cJSON_IsArray(value)) {
                int vn = cJSON_GetArraySize(value);
                for (int j = 0; j < vn; j++) {
                    cJSON *v = cJSON_GetArrayItem(value, j);
                    if (cJSON_IsString(v)) {
                        char *s = subst_all(v->valuestring, player, version_id,
                                            game_dir, assets_dir, natives_dir, classpath);
                        sv_push(out, s);
                        free(s);
                    }
                }
            }
        }
    }
}

/* ---------- 构建 classpath ---------- */
static char *build_classpath(cJSON *version_json, const char *mc_dir,
                             const char *version) {
    StrVec cp;
    sv_init(&cp);

    cJSON *libraries = cJSON_GetObjectItemCaseSensitive(version_json, "libraries");
    if (cJSON_IsArray(libraries)) {
        int n = cJSON_GetArraySize(libraries);
        for (int i = 0; i < n; i++) {
            cJSON *lib = cJSON_GetArrayItem(libraries, i);
            cJSON *downloads = cJSON_GetObjectItemCaseSensitive(lib, "downloads");
            if (!downloads) continue;
            cJSON *artifact = cJSON_GetObjectItemCaseSensitive(downloads, "artifact");
            if (!artifact) continue;
            cJSON *path = cJSON_GetObjectItemCaseSensitive(artifact, "path");
            if (!cJSON_IsString(path) ||
                !is_safe_relative_path(path->valuestring)) continue;

            char full[PATH_MAX];
            char lib_dir[PATH_MAX];
            int length = snprintf(lib_dir, sizeof(lib_dir), "%s/libraries", mc_dir);
            if (length < 0 || (size_t)length >= sizeof(lib_dir) ||
                path_join_relative(full, sizeof(full), lib_dir,
                                   path->valuestring) != 0) continue;
            sv_push(&cp, full);
        }
    }

    char client_jar[PATH_MAX];
    snprintf(client_jar, sizeof(client_jar), "%s/versions/%s/%s.jar",
             mc_dir, version, version);
    sv_push(&cp, client_jar);

    /* Java uses a platform-specific separator for classpaths. */
    size_t total = 0;
    for (size_t i = 0; i < cp.len; i++) total += strlen(cp.items[i]) + 1;
    char *result = malloc(total + 1);
    if (!result) {
        sv_free(&cp);
        return NULL;
    }
    result[0] = '\0';
    for (size_t i = 0; i < cp.len; i++) {
        if (i > 0) {
#ifdef _WIN32
            strcat(result, ";");
#else
            strcat(result, ":");
#endif
        }
        strcat(result, cp.items[i]);
    }

    sv_free(&cp);
    return result;
}

/* ---------- 下载依赖库 ---------- */
static int download_libraries(cJSON *version_json, const char *mc_dir) {
    cJSON *libraries = cJSON_GetObjectItemCaseSensitive(version_json, "libraries");
    if (!cJSON_IsArray(libraries)) return 0;

    char lib_dir[PATH_MAX];
    snprintf(lib_dir, sizeof(lib_dir), "%s/libraries", mc_dir);

    int n = cJSON_GetArraySize(libraries);
    for (int i = 0; i < n; i++) {
        cJSON *lib = cJSON_GetArrayItem(libraries, i);

        /* 检查 rules（例如只适用于特定系统） */
        if (!rules_allow(lib, current_os_name())) continue;

        cJSON *downloads = cJSON_GetObjectItemCaseSensitive(lib, "downloads");
        if (!downloads) continue;
        cJSON *artifact = cJSON_GetObjectItemCaseSensitive(downloads, "artifact");
        if (artifact) {
            const char *url = json_get_string(artifact, "url");
            const char *path = json_get_string(artifact, "path");
            if (url && path) {
                char dest[PATH_MAX];
                if (path_join_relative(dest, sizeof(dest), lib_dir, path) != 0) {
                    fprintf(stderr, "拒绝不安全的依赖库路径: %s\n", path);
                    continue;
                }
                if (access(dest, F_OK) != 0) {
                    char tmp[PATH_MAX];
                    strcpy(tmp, dest);
                    for (char *p = tmp + 1; *p; p++) {
                        if (*p == '/') {
                            *p = '\0';
                            mkdir(tmp, 0755);
                            *p = '/';
                        }
                    }
                    printf("[lib] %s\n", path);
                    if (download_to_file(url, dest) != 0)
                        fprintf(stderr, "  !! 下载失败: %s\n", url);
                }
            }
        }

        cJSON *classifiers = cJSON_GetObjectItemCaseSensitive(downloads, "classifiers");
        if (classifiers) {
            char key[64];
            snprintf(key, sizeof(key), "natives-%s", current_os_name());
            cJSON *native_artifact = cJSON_GetObjectItemCaseSensitive(classifiers, key);
            if (native_artifact) {
                const char *url = json_get_string(native_artifact, "url");
                const char *path = json_get_string(native_artifact, "path");
                if (url && path) {
                    char dest[PATH_MAX];
                    if (path_join_relative(dest, sizeof(dest), lib_dir, path) != 0) {
                        fprintf(stderr, "拒绝不安全的 Native 路径: %s\n", path);
                        continue;
                    }
                    if (access(dest, F_OK) != 0) {
                        char tmp[PATH_MAX];
                        strcpy(tmp, dest);
                        for (char *p = tmp + 1; *p; p++) {
                            if (*p == '/') { *p = '\0'; mkdir(tmp, 0755); *p = '/'; }
                        }
                        printf("[native] %s\n", path);
                        download_to_file(url, dest);
                    }
                }
            }
        }
    }
    return 0;
}

/* ---------- 下载客户端 jar ---------- */
static int download_client_jar(cJSON *version_json, const char *mc_dir,
                               const char *version) {
    cJSON *downloads = cJSON_GetObjectItemCaseSensitive(version_json, "downloads");
    if (!downloads) return 0;
    cJSON *client = cJSON_GetObjectItemCaseSensitive(downloads, "client");
    if (!client) return 0;

    const char *url = json_get_string(client, "url");
    if (!url) return 0;

    char dest[PATH_MAX];
    snprintf(dest, sizeof(dest), "%s/versions/%s/%s.jar", mc_dir, version, version);

    if (access(dest, F_OK) == 0) return 0;

    printf("[jar] %s\n", dest);
    return download_to_file(url, dest);
}

static cJSON *read_json_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *text = malloc((size_t)fsize + 1);
    if (!text) { fclose(fp); return NULL; }
    size_t got = fread(text, 1, (size_t)fsize, fp);
    text[got] = '\0';
    fclose(fp);
    cJSON *json = cJSON_Parse(text);
    free(text);
    return json;
}

static cJSON *resolve_version(cJSON *root, const char *mc_dir);

static cJSON *resolve_version(cJSON *root, const char *mc_dir) {
    const char *parent_id = json_get_string(root, "inheritsFrom");
    cJSON *result = cJSON_Duplicate(root, 1);
    if (!parent_id) return result;
    if (!is_safe_path_component(parent_id)) return result;

    char parent_path[PATH_MAX];
    snprintf(parent_path, sizeof(parent_path),
             "%s/versions/%s/%s.json", mc_dir, parent_id, parent_id);
    cJSON *parent = read_json_file(parent_path);
    if (!parent) return result;
    parent = resolve_version(parent, mc_dir);

    cJSON *fields[] = { cJSON_GetObjectItemCaseSensitive(parent, "mainClass"),
                        cJSON_GetObjectItemCaseSensitive(parent, "minecraftArguments"),
                        cJSON_GetObjectItemCaseSensitive(parent, "assetIndex"),
                        cJSON_GetObjectItemCaseSensitive(parent, "assets"),
                        cJSON_GetObjectItemCaseSensitive(parent, "javaVersion"),
                        cJSON_GetObjectItemCaseSensitive(parent, "downloads") };
    const char *names[] = {"mainClass", "minecraftArguments", "assetIndex",
                           "assets", "javaVersion", "downloads"};
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        if (!fields[i]) continue;
        cJSON *child = cJSON_GetObjectItemCaseSensitive(result, names[i]);
        if (!child) cJSON_AddItemToObject(result, names[i],
                                          cJSON_Duplicate(fields[i], 1));
    }

    cJSON *parent_libs = cJSON_GetObjectItemCaseSensitive(parent, "libraries");
    cJSON *child_libs = cJSON_GetObjectItemCaseSensitive(result, "libraries");
    if (cJSON_IsArray(parent_libs)) {
        cJSON *libs = cJSON_CreateArray();
        int pn = cJSON_GetArraySize(parent_libs);
        for (int i = 0; i < pn; i++)
            cJSON_AddItemToArray(libs, cJSON_Duplicate(cJSON_GetArrayItem(parent_libs, i), 1));
        int cn = cJSON_IsArray(child_libs) ? cJSON_GetArraySize(child_libs) : 0;
        for (int i = 0; i < cn; i++)
            cJSON_AddItemToArray(libs, cJSON_Duplicate(cJSON_GetArrayItem(child_libs, i), 1));
        cJSON_DeleteItemFromObject(result, "libraries");
        cJSON_AddItemToObject(result, "libraries", libs);
    }

    cJSON *parent_args = cJSON_GetObjectItemCaseSensitive(parent, "arguments");
    cJSON *child_args = cJSON_GetObjectItemCaseSensitive(result, "arguments");
    if (cJSON_IsObject(parent_args) && cJSON_IsObject(child_args)) {
        cJSON *parent_jvm = cJSON_GetObjectItemCaseSensitive(parent_args, "jvm");
        cJSON *parent_game = cJSON_GetObjectItemCaseSensitive(parent_args, "game");
        cJSON *child_jvm = cJSON_GetObjectItemCaseSensitive(child_args, "jvm");
        cJSON *child_game = cJSON_GetObjectItemCaseSensitive(child_args, "game");
        if (cJSON_IsArray(parent_jvm) && cJSON_IsArray(child_jvm)) {
            cJSON_DeleteItemFromObject(child_args, "jvm");
            cJSON *merged = cJSON_CreateArray();
            int n = cJSON_GetArraySize(parent_jvm);
            for (int i = 0; i < n; i++) cJSON_AddItemToArray(merged, cJSON_Duplicate(cJSON_GetArrayItem(parent_jvm, i), 1));
            n = cJSON_GetArraySize(child_jvm);
            for (int i = 0; i < n; i++) cJSON_AddItemToArray(merged, cJSON_Duplicate(cJSON_GetArrayItem(child_jvm, i), 1));
            cJSON_AddItemToObject(child_args, "jvm", merged);
        }
        if (cJSON_IsArray(parent_game) && cJSON_IsArray(child_game)) {
            cJSON_DeleteItemFromObject(child_args, "game");
            cJSON *merged = cJSON_CreateArray();
            int n = cJSON_GetArraySize(parent_game);
            for (int i = 0; i < n; i++) cJSON_AddItemToArray(merged, cJSON_Duplicate(cJSON_GetArrayItem(parent_game, i), 1));
            n = cJSON_GetArraySize(child_game);
            for (int i = 0; i < n; i++) cJSON_AddItemToArray(merged, cJSON_Duplicate(cJSON_GetArrayItem(child_game, i), 1));
            cJSON_AddItemToObject(child_args, "game", merged);
        }
    }
    cJSON_Delete(parent);
    return result;
}

static void download_assets(cJSON *version_json, const char *mc_dir) {
    cJSON *asset_index = cJSON_GetObjectItemCaseSensitive(version_json, "assetIndex");
    if (!cJSON_IsObject(asset_index)) return;
    const char *url = json_get_string(asset_index, "url");
    const char *id = json_get_string(asset_index, "id");
    if (!url || !id || !is_safe_path_component(id)) return;

    char indexes[PATH_MAX], index_path[PATH_MAX];
    char assets_dir[PATH_MAX];
    snprintf(assets_dir, sizeof(assets_dir), "%s/assets", mc_dir);
    mkdir(assets_dir, 0755);
    snprintf(indexes, sizeof(indexes), "%s/assets/indexes", mc_dir);
    mkdir(indexes, 0755);
    snprintf(index_path, sizeof(index_path), "%s/%s.json", indexes, id);
    if (access(index_path, F_OK) != 0)
        if (download_to_file(url, index_path) != 0) return;

    cJSON *index = read_json_file(index_path);
    if (!index) return;
    cJSON *objects = cJSON_GetObjectItemCaseSensitive(index, "objects");
    cJSON *object = NULL;
    cJSON_ArrayForEach(object, objects) {
        cJSON *hash_item = cJSON_GetObjectItemCaseSensitive(object, "hash");
        if (!cJSON_IsString(hash_item)) continue;
        const char *hash = hash_item->valuestring;
        if (strlen(hash) != 40) continue;
        bool valid_hash = true;
        for (size_t i = 0; i < 40; i++) {
            if (!((hash[i] >= '0' && hash[i] <= '9') ||
                  (hash[i] >= 'a' && hash[i] <= 'f') ||
                  (hash[i] >= 'A' && hash[i] <= 'F'))) {
                valid_hash = false;
                break;
            }
        }
        if (!valid_hash) continue;
        char dir[PATH_MAX], dest[PATH_MAX];
        snprintf(dir, sizeof(dir), "%s/assets/objects/%c%c", mc_dir,
                 hash[0], hash[1]);
        mkdir(dir, 0755);
        snprintf(dest, sizeof(dest), "%s/%s", dir, hash);
        if (access(dest, F_OK) == 0) continue;
        char asset_url[512];
        snprintf(asset_url, sizeof(asset_url),
                 "https://resources.download.minecraft.net/%c%c/%s",
                 hash[0], hash[1], hash);
        download_to_file(asset_url, dest);
    }
    cJSON_Delete(index);
}

/* ---------- 主入口 ---------- */
int launch_minecraft_with_memory(const char *mc_dir, const char *version,
                                 const char *username, const char *java_path,
                                 const char *natives_dir, const char *max_memory) {
    if (!is_safe_path_component(version)) {
        fprintf(stderr, "版本标识不安全: %s\n", version);
        return 1;
    }

    const char *os = current_os_name();

    /* 1. 读取版本 JSON */
    char version_json_path[PATH_MAX];
    snprintf(version_json_path, sizeof(version_json_path),
             "%s/versions/%s/%s.json", mc_dir, version, version);

    cJSON *version_json = read_json_file(version_json_path);
    if (!version_json) {
        fprintf(stderr, "找不到版本 JSON: %s\n", version_json_path);
        return 1;
    }
    cJSON *resolved = resolve_version(version_json, mc_dir);
    cJSON_Delete(version_json);
    version_json = resolved;
    if (!version_json) {
        fprintf(stderr, "版本 JSON 解析失败\n");
        return 1;
    }

    /* 2. 下载依赖库和客户端 jar */
    printf("== 下载依赖库 ==\n");
    download_libraries(version_json, mc_dir);
    printf("== 下载客户端 jar ==\n");
    download_client_jar(version_json, mc_dir, version);
    printf("== 下载资源文件 ==\n");
    download_assets(version_json, mc_dir);

    /* 3. 解压 natives */
    printf("== 提取 natives ==\n");
    cJSON *libraries = cJSON_GetObjectItemCaseSensitive(version_json, "libraries");
    if (cJSON_IsArray(libraries)) {
        int n = cJSON_GetArraySize(libraries);
        for (int i = 0; i < n; i++) {
            cJSON *lib = cJSON_GetArrayItem(libraries, i);
            if (!rules_allow(lib, os)) continue;

            cJSON *downloads = cJSON_GetObjectItemCaseSensitive(lib, "downloads");
            if (!downloads) continue;
            cJSON *classifiers = cJSON_GetObjectItemCaseSensitive(downloads, "classifiers");
            if (!classifiers) continue;

            /* 查找 natives-linux / natives-windows / natives-osx */
            char classifier_key[64];
            snprintf(classifier_key, sizeof(classifier_key), "natives-%s", os);
            cJSON *native_artifact = cJSON_GetObjectItemCaseSensitive(classifiers, classifier_key);
            if (!native_artifact) continue;

            const char *path = json_get_string(native_artifact, "path");
            if (!path || !is_safe_relative_path(path)) continue;

            char jar_path[PATH_MAX];
            char lib_dir[PATH_MAX];
            int length = snprintf(lib_dir, sizeof(lib_dir), "%s/libraries", mc_dir);
            if (length < 0 || (size_t)length >= sizeof(lib_dir) ||
                path_join_relative(jar_path, sizeof(jar_path), lib_dir, path) != 0)
                continue;

            if (access(jar_path, F_OK) == 0) {
                extract_natives(jar_path, natives_dir);
            }
        }
    }

    /* 4. 构建 classpath */
    char *classpath = build_classpath(version_json, mc_dir, version);

    /* 5. 拼接 JVM 和游戏参数 */
    StrVec jvm_args, game_args;
    sv_init(&jvm_args);
    sv_init(&game_args);

    char game_dir[PATH_MAX], assets_dir[PATH_MAX];
    snprintf(game_dir, sizeof(game_dir), "%s", mc_dir);
    snprintf(assets_dir, sizeof(assets_dir), "%s/assets", mc_dir);

    /* 基础 JVM 参数 */
    char memory_arg[64];
    snprintf(memory_arg, sizeof(memory_arg), "-Xmx%s",
             max_memory && *max_memory ? max_memory : "2G");
    sv_push(&jvm_args, memory_arg);

    /* 直接收集 JSON 中的 jvm 参数 */
    cJSON *arguments = cJSON_GetObjectItemCaseSensitive(version_json, "arguments");
    if (arguments) {
        cJSON *jvm = cJSON_GetObjectItemCaseSensitive(arguments, "jvm");
        if (cJSON_IsArray(jvm))
            collect_arguments(jvm, os, username, version, game_dir,
                              assets_dir, natives_dir, classpath, &jvm_args);

        cJSON *game = cJSON_GetObjectItemCaseSensitive(arguments, "game");
        if (cJSON_IsArray(game))
            collect_arguments(game, os, username, version, game_dir,
                              assets_dir, natives_dir, classpath, &game_args);
    }

    /* 兼容旧版 minecraftArguments（≤1.12.2） */
    const char *legacy_args = json_get_string(version_json, "minecraftArguments");
    if (legacy_args) {
        char *copy = strdup(legacy_args);
        char *token = strtok(copy, " ");
        while (token) {
            char *s = subst_all(token, username, version, game_dir,
                                assets_dir, natives_dir, classpath);
            sv_push(&game_args, s);
            free(s);
            token = strtok(NULL, " ");
        }
        free(copy);
    }

    /* 确保 -cp 和主类存在 */
    bool has_cp = false;
    for (size_t i = 0; i < jvm_args.len; i++)
        if (strcmp(jvm_args.items[i], "-cp") == 0 ||
            strcmp(jvm_args.items[i], "-classpath") == 0) has_cp = true;

    StrVec final_args;
    sv_init(&final_args);

    /* java 可执行文件 */
    sv_push(&final_args, java_path);

    /* JVM 参数 */
    for (size_t i = 0; i < jvm_args.len; i++)
        sv_push(&final_args, jvm_args.items[i]);

    if (!has_cp) {
        sv_push(&final_args, "-cp");
        sv_push(&final_args, classpath);
    }

    /* 主类 */
    const char *main_class = json_get_string(version_json, "mainClass");
    if (!main_class) main_class = "net.minecraft.client.main.Main";
    sv_push(&final_args, main_class);

    /* 游戏参数 */
    for (size_t i = 0; i < game_args.len; i++)
        sv_push(&final_args, game_args.items[i]);

    /* 6. 打印并启动 */
    printf("\n== 启动命令 ==\n");
    for (size_t i = 0; i < final_args.len; i++)
        printf("%s ", final_args.items[i]);
    printf("\n\n");

#ifdef _WIN32
    intptr_t process_status = _spawnvp(_P_WAIT, java_path,
                                       (const char * const *)final_args.items);
    if (process_status == -1) {
        perror("启动 Java 失败");
        process_status = 1;
    }
#else
    pid_t pid;
    int status;
    if (posix_spawn(&pid, java_path, NULL, NULL, final_args.items, environ) != 0) {
        perror("posix_spawn");
        status = 1;
    } else {
        waitpid(pid, &status, 0);
    }
#endif

    /* 清理 */
    sv_free(&jvm_args);
    sv_free(&game_args);
    sv_free(&final_args);
    free(classpath);
    cJSON_Delete(version_json);

#ifdef _WIN32
    return (int)process_status;
#else
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
}

int launch_minecraft(const char *mc_dir, const char *version,
                     const char *username, const char *java_path,
                     const char *natives_dir) {
    return launch_minecraft_with_memory(mc_dir, version, username,
                                        java_path, natives_dir, "2G");
}

