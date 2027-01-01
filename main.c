#include "launch.h"
#include "download.h"
#include "path_utils.h"
#include <cjson/cJSON.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <sys/stat.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define mkdir(path, mode) _mkdir(path)
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define DEFAULT_MANIFEST_URL "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"

static void usage(const char *prog) {
    fprintf(stdout,
        "MC Launcher | 轻量开源 Minecraft 启动器\n"
        "用法:\n"
        "  %s                         交互式终端菜单\n"
        "  %s help                    查看新手帮助\n"
        "  %s list [游戏目录]         列出已安装版本\n"
        "  %s versions [游戏目录]     列出远程可用版本\n"
        "  %s install <版本> [选项]   下载并安装版本\n"
        "  %s launch <版本> [选项]    启动游戏\n"
        "  %s info [游戏目录]         显示启动器信息\n"
        "\n"
        "启动选项:\n"
#ifdef _WIN32
        "  --game-dir <目录>          游戏目录（默认 %APPDATA%/.minecraft）\n"
#else
        "  --game-dir <目录>          游戏目录（默认 ~/.minecraft）\n"
#endif
        "  --username <名字>          离线玩家名（默认 Player）\n"
        "  --java <路径>              Java 可执行文件（默认 java）\n"
        "  --memory <大小>            最大内存，例如 2G 或 4096M\n"
        "  --help                     显示帮助\n",
        prog, prog, prog, prog, prog, prog, prog);
}

static void beginner_help(const char *prog) {
    usage(prog);
    fprintf(stdout,
        "\n新手快速开始:\n"
        "  1. 安装 Java（版本需符合所选 Minecraft 版本要求）。\n"
        "  2. 查看可用版本: %s versions\n"
        "  3. 安装游戏版本: %s install <版本>\n"
        "  4. 离线启动:     %s launch <版本> --username Player\n"
        "\n账号与安全:\n"
        "  当前版本仅支持离线玩家名，不提供正版 Microsoft 账号登录。\n"
        "  离线模式不能验证正版所有权，也不能加入要求正版验证的服务器。\n"
        "  请勿向启动器输入或保存 Microsoft 密码、访问令牌或客户端密钥。\n"
        "\n常用示例:\n"
        "  %s launch 1.20.4 --username Steve --memory 4G\n"
        "  %s list --game-dir <目录>\n",
        prog, prog, prog, prog, prog);
}

static int is_help_command(const char *arg) {
    if (!arg) return 0;
    if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) return 1;
    return (arg[0] == 'h' || arg[0] == 'H') &&
           (arg[1] == 'e' || arg[1] == 'E') &&
           (arg[2] == 'l' || arg[2] == 'L') &&
           (arg[3] == 'p' || arg[3] == 'P') && arg[4] == '\0';
}

static char *default_game_dir(void) {
#ifdef _WIN32
    const char *home = getenv("APPDATA");
    if (!home || !*home) home = ".";
    size_t n = strlen(home) + strlen("/.minecraft") + 1;
    char *dir = malloc(n);
    if (dir) snprintf(dir, n, "%s/.minecraft", home);
#else
    const char *home = getenv("HOME");
    if (!home || !*home) home = ".";
    size_t n = strlen(home) + strlen("/.minecraft") + 1;
    char *dir = malloc(n);
    if (dir) snprintf(dir, n, "%s/.minecraft", home);
#endif
    return dir;
}

static int mkdirs(const char *path) {
    char tmp[PATH_MAX];
    size_t len = strlen(path);
    if (!len || len >= sizeof(tmp)) return -1;
    strcpy(tmp, path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int parse_launch_args(int argc, char **argv, int start,
                             char **game_dir, char **username,
                             char **java_path, char **memory) {
    for (int i = start; i < argc; i++) {
        if (strcmp(argv[i], "--game-dir") == 0 && i + 1 < argc) {
            *game_dir = argv[++i];
        } else if (strcmp(argv[i], "--username") == 0 && i + 1 < argc) {
            *username = argv[++i];
        } else if (strcmp(argv[i], "--java") == 0 && i + 1 < argc) {
            *java_path = argv[++i];
        } else if (strcmp(argv[i], "--memory") == 0 && i + 1 < argc) {
            *memory = argv[++i];
        } else if (argv[i][0] != '-') {
            if (!*game_dir) *game_dir = argv[i];
        } else {
            fprintf(stderr, "未知选项: %s\n", argv[i]);
            return -1;
        }
    }
    return 0;
}

static int cmd_list(const char *game_dir) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/versions", game_dir);
    DIR *dir = opendir(path);
    if (!dir) {
        printf("未找到已安装版本（目录不存在：%s）\n", path);
        return 0;
    }

    printf("已安装版本：%s\n", path);
    struct dirent *entry;
    int count = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        char json_path[PATH_MAX];
        snprintf(json_path, sizeof(json_path), "%s/%s/%s.json",
                 path, entry->d_name, entry->d_name);
        struct stat st;
        if (stat(json_path, &st) == 0) {
            printf("  %s\n", entry->d_name);
            count++;
        }
    }
    closedir(dir);
    if (!count) printf("  （无）\n");
    return 0;
}

static cJSON *download_manifest(void) {
    char *text = NULL;
    size_t len = 0;
    printf("正在读取版本清单...\n");
    if (download_to_memory(DEFAULT_MANIFEST_URL, &text, &len) != 0 || !text) {
        fprintf(stderr, "无法读取官方版本清单\n");
        return NULL;
    }
    cJSON *manifest = cJSON_Parse(text);
    free(text);
    return manifest;
}

static int cmd_versions(void) {
    cJSON *manifest = download_manifest();
    if (!manifest) return 1;
    cJSON *versions = cJSON_GetObjectItemCaseSensitive(manifest, "versions");
    printf("版本列表：\n");
    int n = cJSON_GetArraySize(versions);
    int shown = 0;
    for (int i = 0; i < n && shown < 30; i++) {
        cJSON *v = cJSON_GetArrayItem(versions, i);
        const char *id = cJSON_GetObjectItemCaseSensitive(v, "id")->valuestring;
        const char *type = cJSON_GetObjectItemCaseSensitive(v, "type")->valuestring;
        printf("  %-16s %s\n", id, type);
        shown++;
    }
    cJSON_Delete(manifest);
    return 0;
}

static int cmd_install(const char *game_dir, const char *version) {
    if (!is_safe_path_component(version)) {
        fprintf(stderr, "版本标识不安全: %s\n", version);
        return 1;
    }

    cJSON *manifest = download_manifest();
    if (!manifest) return 1;
    cJSON *versions = cJSON_GetObjectItemCaseSensitive(manifest, "versions");
    const char *url = NULL;
    char static_url[1024] = {0};
    int n = cJSON_GetArraySize(versions);
    for (int i = 0; i < n; i++) {
        cJSON *v = cJSON_GetArrayItem(versions, i);
        cJSON *id = cJSON_GetObjectItemCaseSensitive(v, "id");
        if (id && cJSON_IsString(id) && strcmp(id->valuestring, version) == 0) {
            cJSON *u = cJSON_GetObjectItemCaseSensitive(v, "url");
            if (u && cJSON_IsString(u)) {
                snprintf(static_url, sizeof(static_url), "%s", u->valuestring);
                url = static_url;
            }
            break;
        }
    }
    cJSON_Delete(manifest);
    if (!url) {
        fprintf(stderr, "找不到版本: %s\n", version);
        return 1;
    }

    char dir[PATH_MAX], json_path[PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/versions/%s", game_dir, version);
    snprintf(json_path, sizeof(json_path), "%s/%s.json", dir, version);
    if (mkdirs(dir) != 0) {
        fprintf(stderr, "无法创建版本目录: %s\n", dir);
        return 1;
    }
    printf("正在安装 %s...\n", version);
    if (download_to_file(url, json_path) != 0) {
        fprintf(stderr, "无法下载版本 JSON\n");
        return 1;
    }
    FILE *fp = fopen(json_path, "rb");
    if (!fp) return 1;
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *text = malloc((size_t)size + 1);
    fread(text, 1, (size_t)size, fp);
    text[size] = '\0';
    fclose(fp);
    cJSON *vjson = cJSON_Parse(text);
    free(text);
    if (!vjson) return 1;
    cJSON *downloads = cJSON_GetObjectItemCaseSensitive(vjson, "downloads");
    cJSON *client = downloads ? cJSON_GetObjectItemCaseSensitive(downloads, "client") : NULL;
    cJSON *client_url = client ? cJSON_GetObjectItemCaseSensitive(client, "url") : NULL;
    char jar_path[PATH_MAX];
    snprintf(jar_path, sizeof(jar_path), "%s/%s.jar", dir, version);
    if (client_url && cJSON_IsString(client_url) && access(jar_path, F_OK) != 0) {
        printf("[jar] 下载客户端\n");
        if (download_to_file(client_url->valuestring, jar_path) != 0)
            fprintf(stderr, "客户端 Jar 下载失败\n");
    }
    cJSON_Delete(vjson);
    printf("版本 %s 安装完成\n", version);
    return 0;
}

static void interactive_menu(const char *initial_dir) {
    char game_dir[PATH_MAX];
    snprintf(game_dir, sizeof(game_dir), "%s", initial_dir);
    char line[512];
    for (;;) {
        printf("\nMC Launcher | 轻量开源启动器\n"
               "  1. 列出已安装版本\n"
               "  2. 查看远程版本\n"
               "  3. 安装版本\n"
               "  4. 启动游戏\n"
               "  5. 退出\n"
               "  6. HELP 新手帮助\n"
               "游戏目录 [%s]\n"
               "请选择: ", game_dir);
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) break;
        line[strcspn(line, "\r\n")] = '\0';
        if (is_help_command(line)) {
            beginner_help("mc-launcher");
            continue;
        }
        int choice = atoi(line);
        if (choice == 1) cmd_list(game_dir);
        else if (choice == 2) cmd_versions();
        else if (choice == 3) {
            printf("版本号: ");
            fflush(stdout);
            if (fgets(line, sizeof(line), stdin)) {
                line[strcspn(line, "\r\n")] = '\0';
                if (*line) cmd_install(game_dir, line);
            }
        } else if (choice == 4) {
            printf("版本号: ");
            fflush(stdout);
            char version[128] = {0};
            if (!fgets(line, sizeof(line), stdin)) continue;
            line[strcspn(line, "\r\n")] = '\0';
            snprintf(version, sizeof(version), "%s", line);
            if (!*version) continue;
            printf("玩家名 [Player]: ");
            fflush(stdout);
            char username[128] = "Player";
            if (fgets(line, sizeof(line), stdin)) {
                line[strcspn(line, "\r\n")] = '\0';
                if (*line) snprintf(username, sizeof(username), "%s", line);
            }
            char natives[PATH_MAX];
            snprintf(natives, sizeof(natives), "%s/natives/%s", game_dir, version);
            launch_minecraft_with_memory(game_dir, version, username, "java", natives, "2G");
        } else if (choice == 5) break;
        else if (choice == 6) beginner_help("mc-launcher");
        else printf("无效选择\n");
    }
}

int main(int argc, char **argv) {
    char *owned_dir = default_game_dir();
    char *game_dir = owned_dir ? owned_dir : strdup(".");
    char *username = "Player";
    char *java_path = "java";
    char *memory = NULL;

    if (argc < 2) {
        interactive_menu(game_dir);
        free(owned_dir);
        return 0;
    }

    if (is_help_command(argv[1])) {
        beginner_help(argv[0]);
        free(owned_dir);
        return 0;
    }
    if (strcmp(argv[1], "list") == 0) {
        if (argc > 2) game_dir = argv[2];
        int rc = cmd_list(game_dir);
        free(owned_dir);
        return rc;
    }
    if (strcmp(argv[1], "versions") == 0) {
        int rc = cmd_versions();
        free(owned_dir);
        return rc;
    }
    if (strcmp(argv[1], "install") == 0) {
        if (argc < 3) {
            fprintf(stderr, "用法: %s install <版本> [--game-dir <目录>]\n", argv[0]);
            free(owned_dir);
            return 1;
        }
        char *target_dir = NULL;
        if (parse_launch_args(argc, argv, 3, &target_dir, &username,
                              &java_path, &memory) != 0) {
            free(owned_dir);
            return 1;
        }
        if (target_dir) game_dir = target_dir;
        int rc = cmd_install(game_dir, argv[2]);
        free(owned_dir);
        return rc;
    }
    if (strcmp(argv[1], "launch") == 0) {
        if (argc < 3) {
            fprintf(stderr, "用法: %s launch <版本> [选项]\n", argv[0]);
            free(owned_dir);
            return 1;
        }
        char *target_dir = NULL;
        if (parse_launch_args(argc, argv, 3, &target_dir, &username,
                              &java_path, &memory) != 0) {
            free(owned_dir);
            return 1;
        }
        if (target_dir) game_dir = target_dir;
        char natives[PATH_MAX];
        snprintf(natives, sizeof(natives), "%s/natives/%s", game_dir, argv[2]);
        int rc = launch_minecraft_with_memory(game_dir, argv[2], username,
                                              java_path, natives,
                                              memory ? memory : "2G");
        free(owned_dir);
        return rc;
    }
    if (strcmp(argv[1], "info") == 0) {
        if (argc > 2) game_dir = argv[2];
        printf("MC Launcher | 轻量开源 Minecraft 启动器\n"
               "游戏目录: %s\n启动器类型: CLI / terminal\n",
               game_dir);
        free(owned_dir);
        return 0;
    }

    /* 兼容旧参数：<游戏目录> <版本> <用户名> */
    if (argc >= 4) {
        char natives[PATH_MAX];
        snprintf(natives, sizeof(natives), "%s/natives/%s", argv[1], argv[2]);
        int rc = launch_minecraft(argv[1], argv[2], argv[3],
                                  argc > 4 ? argv[4] : "java", natives);
        free(owned_dir);
        return rc;
    }

    fprintf(stderr, "未知命令: %s\n", argv[1]);
    usage(argv[0]);
    free(owned_dir);
    return 1;
}
