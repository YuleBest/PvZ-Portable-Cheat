# DEVELOPMENT.md

从源码构建、CMake 选项与贡献指南。

只想玩游戏的话不需要看这份文档——预编译包在 [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases)，使用说明见 [README.md](README.md)。

项目整体状况见 [PROJECT.md](PROJECT.md)，AI 助手改代码的注意事项见 [AGENTS.md](AGENTS.md)。

---

## 依赖

- **构建系统：** `CMake`（>= 3.12）、`Ninja`
- **编译器：** 支持 C++20 的编译器和标准库（`GCC`、`Clang` 或 `MSVC`）
- **库：** `SDL3`（>= 3.2.12）、`SDL3_mixer`、`libopenmpt`、`libpng`、`libjpeg-turbo`、`zlib`
- **TLS：** `OpenSSL`（本分支新增，AI 与 WebDAV 的 HTTPS 需要；CMake 用 `find_package(OpenSSL REQUIRED)` 查找）
- **图形 API：** `OpenGL ES 2.0` 或 `OpenGL 2.1+` 头文件/驱动

按平台安装依赖：

- **Arch Linux：**
  ```bash
  sudo pacman -S --needed base-devel cmake libjpeg-turbo libopenmpt libpng ninja openssl sdl3 sdl3_mixer
  ```
- **Debian / Ubuntu：**
  ```bash
  sudo apt install cmake ninja-build libjpeg-dev libopenmpt-dev libpng-dev libssl-dev libsdl3-dev libsdl3-mixer-dev
  ```
- **Windows (MSYS2 UCRT64)：**
  ```bash
  pacman -S --needed base-devel mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libopenmpt mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-mixer
  ```
- **macOS (Homebrew)：**
  ```bash
  brew install cmake dylibbundler jpeg-turbo libopenmpt libpng ninja openssl@3 sdl3 sdl3_mixer
  ```

> **静态链接提示：** 若要把 OpenSSL 静态链接进产物（安卓等平台没有系统 OpenSSL），需要用 `no-shared` 编译 OpenSSL，并显式链接 `libssl.a` / `libcrypto.a`。静态 OpenSSL 的 `openssldir` 会固定在构建路径，运行时需要显式加载系统 CA——本分支的 `HttpClient.cpp` 已处理这一点（逐个读取各平台 CA 目录）。

---

## 编译

在仓库根目录配置并构建：

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

对于本地原生构建，也可以通过编译器参数启用 CPU 特定指令集：

```bash
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-march=native" -DCMAKE_CXX_FLAGS="-march=native"
```

---

## CMake 配置选项

在 `cmake -B build` 步骤中传入 `-D<选项>=ON/OFF` 来自定义构建：

| 选项 | 默认值 | 说明 |
| :--- | :--- | :--- |
| `PVZ_DEBUG` | `OFF`（`Debug` 构建中为 `ON`） | 启用游戏内调试作弊键、调试浮层和诊断功能。 |
| `DO_FIX_BUGS` | `OFF` | 应用可选的社区修复，修正原版 1.2.0.1073 的玩法怪癖与缺陷。[^1] |
| `LOW_MEMORY` | `OFF` | 通过关闭资源预缓存降低内存占用（面向内存受限的主机）。 |
| `CONSOLE` | `OFF`（`Debug` 构建中为 `ON`） | 在 Windows 上附加 stdout/stderr 控制台窗口。 |
| `BUILD_STATIC` | `OFF` | 在 Windows（MinGW）和基于 glibc 的 Linux 上静态链接依赖。对于 MSVC，请改用 vcpkg 的 `-static` 三元组。 |

[^1]: `DO_FIX_BUGS` 目前包含以下调整：
    - 修复《我是僵尸》模式中蹦极僵尸重复掉落阳光/物品的问题。
    - 让被魅惑的巨人僵尸砸敌方僵尸而非植物、在《恐怖 Potter》模式中砸花瓶，并投掷被魅惑的小鬼（修正缩放、血量和方向）。
    - 让被魅惑的豌豆/机枪头僵尸向前射击敌方僵尸而非向后。
    - 让被魅惑的火爆辣椒和窝瓜僵尸瞄准并伤害敌方僵尸而非植物（含窝瓜追踪的坐标修正）。
    - 允许被魅惑的火爆辣椒僵尸正确清除僵王的冰/火球和梯子。
    - 同步伴舞僵尸与舞者僵尸的动画（修复「女仆」位移故障）。
    - 修复梯子僵尸恢复手臂时的视觉故障。

> **注意：** 本分支的作弊器功能**不需要** `PVZ_DEBUG`。`PVZ_DEBUG` 只影响上游原有的调试键和诊断功能。

---

## 命令行参数

`-flag <value>` 和 `-flag=<value>` 两种语法都支持。

### 路径覆盖

- `-resdir <路径>`：设置只读游戏素材（`main.pak` 和 `properties/`）所在目录。
- `-savedir <路径>`：覆盖可写数据（存档、缓存、设置、截图）所用目录。

### 网页控制面板

面板默认开启，以下参数用于覆盖默认行为：

- `-web`：显式开启（与默认行为相同，保留用于兼容旧脚本）。
- `-noweb`：关闭网页面板。
- `-listen <地址>`：绑定地址，默认 `127.0.0.1`；设为 `0.0.0.0` 可让局域网设备访问。
- `-webport <端口>`：覆盖默认端口 `8730`。

### 录制与回放游玩过程

演示文件（`.dmo`）记录确定性的输入和随机数状态，用于调试和回归测试。自动命名的录制文件会写到当前工作目录：

- `-record [<路径>]`：把本次游玩录制为 `pvzp-YYYYMMDD-HHMMSS[-N].dmo`，或录制到指定的 `<路径>`。
- `-recnum <N>`：录制新的一次游玩，并只保留最近 `N` 个自动命名的 `pvzp-*.dmo` 文件（自定义命名的文件不受影响）。
- `-play [<路径>]`：回放最近的 `pvzp-*.dmo` 文件，或指定的 `<路径>`。
- `-playnum <N>`：回放第 `N` 个最近的自动命名 `pvzp-*.dmo` 录制（`1` 表示最新）。

---

## 存档数据与转换工具

游戏在 `userdata/` 内使用两类存档文件：

1. **全局用户数据（`users.dat`、`user1.dat` 等）**
   - 存储玩家档案、冒险进度、金币、禅境花园植物和商店购买记录。
   - 使用显式字段序列化，在所有平台上都与原版 PC 年度版直接兼容。

2. **关卡中途存档（`game1_0.v4` 等）**
   - 在关卡中选择「保存并退出」时创建。
   - **`.v4`（默认，可移植）：** 使用类型-长度-值（TLV）标签逐字段序列化游戏对象，可在 Windows、Linux、macOS、Android、iOS、Web 和 Switch 之间自由复制，跨 32/64 位和不同 CPU 架构均可。
   - **`.dat`（旧版）：** 原版格式直接把原始 C++ 结构体转储到磁盘，跨架构会损坏。本程序仍会作为回退加载旧版 `.dat`，并自动迁移到 `.v4`。

### 查看与编辑 `.v4` 存档

仓库包含 `scripts/pvzp-v4-converter.py`，用于查看关卡中途存档或在它与可读的 YAML 之间转换：

```bash
# 查看基本关卡统计（波次、阳光、植物/僵尸数量等）
python3 scripts/pvzp-v4-converter.py info ~/.local/share/io.github.wszqkzqk/PvZPortable/userdata/game1_13.v4

# 把二进制 .v4 存档导出为 YAML 以便查看或编辑
python3 scripts/pvzp-v4-converter.py export ~/.local/share/io.github.wszqkzqk/PvZPortable/userdata/game1_13.v4 level.yaml

# 把修改后的 YAML 重新导入为 .v4 存档（请先备份原文件！）
cp ~/.local/share/io.github.wszqkzqk/PvZPortable/userdata/game1_13.v4 ~/.local/share/io.github.wszqkzqk/PvZPortable/userdata/game1_13.v4.bak
python3 scripts/pvzp-v4-converter.py import level.yaml ~/.local/share/io.github.wszqkzqk/PvZPortable/userdata/game1_13.v4
```

---

## CI 构建

推送后 GitHub Actions 自动构建，产物可在 Actions 页面下载。

| 触发 | 构建范围 |
| :--- | :--- |
| push main / PR | Android + Linux static |
| 手动 `workflow_dispatch`（默认 `scope=android-linux`） | 同上 |
| 手动 `scope=all` | 全部 9 个平台 |
| **打 tag** | 全部 9 个平台 + Release |

9 个构建目标：Linux static、Arch Linux、macOS aarch64、iOS arm64、Android arm64-v8a、Windows MSVC x86 / x64、Windows MSYS2 UCRT64、WebAssembly。

Release 正文由 `Build release notes` 步骤生成：tag 注解正文 + 提交列表（时间正序）+ compare 链接。因此**打 tag 时要写详细的 tag 说明**，它就是 Release 的更新日志：

```bash
git tag -a <上游版本>-cheat.N -F /tmp/tag-message.txt
git push origin <上游版本>-cheat.N
```

### 签名

Android APK 使用固定 release 签名，由 4 个 GitHub secrets 注入：

| Secret | 说明 |
| :--- | :--- |
| `PVZP_KEYSTORE_BASE64` | keystore 文件的 base64 |
| `PVZP_KEYSTORE_PASSWORD` | keystore 密码 |
| `PVZP_KEY_ALIAS` | 密钥别名 |
| `PVZP_KEY_PASSWORD` | 密钥密码 |

Secrets 缺失时（fork 出去的仓库）自动回退 debug 签名——每次构建密钥都不同，无法覆盖安装。

### 已知失败

以下 job 失败不影响产物：

- `Deploy WebAssembly to GitHub Pages`：仓库未启用 Pages 时会失败。Pages 已在 Settings → Pages 里把 Source 设为 **GitHub Actions**，启用后 WASM 版会发布到 `https://yulebest.github.io/PvZ-Portable-Cheat/`（网页版不含游戏素材，用户需自行上传）。

`Publish to AUR` job 已删除（缺 AUR secrets，永远失败且无实际作用）。`archlinux/PKGBUILD-AUR` 文件仍保留，但不再被 CI 使用。

---

## 贡献

欢迎提交 issue 与 PR。作弊器相关的问题请注明使用的平台与版本号（面板右下角或启动日志里能看到）。

### 开发者注意事项

- **格式 v4 存档兼容：**
  - 引入新的序列化字段时，务必分配新的 TLV ID；绝不要复用已有 ID。
  - 加载缺少新字段的旧 `.v4` 存档时，提供合理的默认值。
  - 绝不要为布局相关的类型转储原始 C++ 结构体；使用定宽基础类型显式序列化字段。

- **Board 成员与存档兼容：**
  - `SaveGame` 的 legacy 原始字节同步区间是 `[&mPaused, Board 末尾]`。在 `mPaused` **之后**添加成员会改变该区间大小，导致老存档读取失败。
  - 在 `mPaused` **之前**添加成员是安全的（v4 存档用显式字段表，不同步新字段）。
  - 新增的作弊器开关统一放在 `LawnApp`，不参与任何原始字节同步。

- **阵容 JSON 的缓存 key：**
  - 阵容数据在 `WebControl::PublishState()` 里按 key 缓存，避免每帧重建。key 必须覆盖所有会改变阵容的输入：关卡号、`mGameMode`、是否关卡介绍、种子槽位数、商店购买植物的位图。遗漏其中任何一项都会导致「数值变了但网页还是旧数据」。

- **CA 证书：**
  - 安卓的 `cacerts` 目录用 BoringSSL 的 subject hash 命名，OpenSSL 的 `<hash>.<n>` 目录查找认不出来，而且目录模式返回成功并不代表加载到了证书。必须逐个文件加载。

- **金币单位：**
  - `PlayerInfo::mCoins` 的单位是「十分之一美元」，界面显示时会乘 10（`LawnApp::GetMoneyString`）。外部传入的显示金额要 `/ 10` 才能存。

- **平台条件编译：**
  - `WebControl` / `AiClient` / `HttpClient` 在 Windows 与 Emscripten 下用 `PVZP_*_DISABLED` 宏关闭。改动这些文件时不要引入 POSIX 专有函数（`strptime`、`timegm`、`utime` 等）。
  - 访问 `SeedBank` 成员需要 include `Lawn/SeedPacket.h`（只有前置声明会报 incomplete type）。

<details>
<summary>SexyAppFramework 编码约定（点击展开）</summary>

来自原始 SexyAppFramework 文档：

> 该框架与许多其他 API 不同之处在于，某些类属性并没有包装在访问器方法中，而是可以直接通过公有成员数据访问。例如，你的应用窗口标题是在创建窗口前通过给应用对象中的 `std::string mTitle` 赋值来设置的。我们认为在许多情况下这减少了实现一个类所需的代码量。另一个值得注意的是变量使用的前缀记法：`m` 表示类成员，`the` 表示传给方法或函数的参数，`a` 表示局部变量。
</details>

---

## 与上游同步

本仓库是 [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 的 fork（已脱离 fork 网络）。上游 remote 已固定为 `upstream`：

```bash
git fetch upstream --tags
git log --oneline HEAD..upstream/main      # 看上游带来了什么
git merge upstream/main
```

合并时的高冲突文件：`src/Lawn/Board.cpp` / `.h`、`README.md` / `.en.md`、`.github/workflows/ci.yml`、`src/LawnApp.cpp` / `.h`。`src/PvzpLib/*` 是全新目录，不会冲突。

脱离 fork 网络后**不能直接给上游提 PR**；需要回馈时得临时 fork 一次上游。

---

## 许可证

**上游版权：Copyright (C) 2026 Zhou Qiankang `<wszqkzqk@qq.com>`**

本项目代码采用 [**GNU 宽通用公共许可证 v3.0 或更高版本**](https://www.gnu.org/licenses/lgpl-3.0.html)（`LGPL-3.0-or-later`）授权。完整许可证文本见仓库根目录的 `LICENSE`（LGPL-3.0）和 `COPYING`（GPL-3.0）。代码按「现状」提供，不附带任何形式的担保。本分支的修改同样遵循 LGPL-3.0-or-later。

- **知识产权：**《植物大战僵尸》及所有原始游戏素材归 PopCap Games 和 Electronic Arts 所有。LGPL-3.0-or-later 许可证仅适用于本仓库中的源代码。项目图标和平台标志由上游作者制作，不是 PopCap/EA 的官方素材。
- **PopCap Games Framework：** `src/SexyAppFramework` 的部分内容源自 [PopCap Games Framework](src/SexyAppFramework/LICENSE)，已由社区在 LGPL-3.0-or-later 许可证下重构和现代化：
  > *"本产品包含 PopCap Games Framework 的部分内容，© 2005-2009 PopCap Games, Inc. 保留所有权利。(http://popcapframework.sourceforge.net/)。"*
