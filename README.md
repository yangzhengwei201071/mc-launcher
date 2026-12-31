# MC Launcher (C Language)

一个使用纯 C 语言编写的《我的世界》(Minecraft) 终端启动器。

## 功能

- 交互式终端菜单
- 命令行列出、安装和启动版本
- 官方 Minecraft 版本清单
- 自动下载客户端 Jar、Libraries 和游戏资源
- 自动解压平台 Native 库
- 支持继承版本（`inheritsFrom`）
- 支持离线玩家名称和自定义 Java、内存参数
- 兼容旧版 `minecraftArguments` 启动格式

## 编译

Arch Linux / CachyOS：

```bash
sudo pacman -S base-devel curl cjson libzip
make
```

Ubuntu / Debian：

```bash
sudo apt install build-essential libcurl4-openssl-dev libcjson-dev libzip-dev
make
```

## 使用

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
