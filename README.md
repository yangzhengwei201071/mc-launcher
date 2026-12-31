# MC Launcher

轻量、开源的 Minecraft 命令行启动器：用简洁命令安装版本、管理游戏目录并启动游戏。面向玩家易上手，也欢迎 C 开发者一起改进。

Linux、macOS 与 Windows (MinGW-w64/MSYS2) 均提供构建支持。项目以 C 编写，使用 Mojang 官方版本清单与下载源。

## 功能亮点

- 交互式终端菜单
- `HELP` / `help` 新手指引与命令行操作
- 命令行列出、安装和启动游戏版本
- 官方 Minecraft 版本清单
- 自动下载客户端 Jar、Libraries 和游戏资源
- 自动解压平台 Native 库
- 支持继承版本（`inheritsFrom`）
- 支持离线玩家名称、自定义 Java 和内存参数
- 兼容旧版 `minecraftArguments` 启动格式

> 当前仅支持离线玩家名，尚未实现 Microsoft 正版账号登录；离线身份不能通过正版验证服务器的身份校验。

## 构建依赖

Linux (Arch Linux / CachyOS)：

```bash
sudo pacman -S base-devel curl cjson libzip
make
```

Linux (Ubuntu / Debian)：

```bash
sudo apt install build-essential libcurl4-openssl-dev libcjson-dev libzip-dev
make
```

macOS (Homebrew)：

```bash
brew install curl cjson libzip
make
```

Windows：安装 MSYS2，打开 **MINGW64** 终端后运行：

```bash
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-make \
  mingw-w64-x86_64-curl mingw-w64-x86_64-cjson mingw-w64-x86_64-libzip
make
```

运行 `make test` 可执行路径校验测试；`make clean` 清除本地构建产物。

## 使用指南

交互式菜单：

```bash
./mc-launcher
```

列出已安装版本：

```bash
./mc-launcher list
```

查看官方版本：

```bash
./mc-launcher versions
```

查看帮助（支持大小写）：

```bash
./mc-launcher HELP
./mc-launcher help
```

安装版本：

```bash
./mc-launcher install 1.20.4
```

启动游戏：

```bash
./mc-launcher launch 1.20.4 \
  --game-dir ~/.minecraft \
  --username Steve \
  --java /usr/bin/java \
  --memory 4G
```

旧版兼容调用方式：

```bash
./mc-launcher ~/.minecraft 1.20.4 Steve /usr/bin/java
```

## 开发

欢迎提交 bug 报告与改进建议。改动前可先运行 `make test` 和 `make`；依赖版本与安全修复欢迎通过 pull request 贡献。
