<div align="center">
    <!-- title -->
    <h1 align="center">PvZ-Portable-Cheat</h1>
    <!-- lang -->
    <div>
        <a href="README.md">🇨🇳 简体中文 · </a>
        <a href="README_en.md">🇺🇸 English</a>
    </div>
    <a href="#作弊器功能">作弊器功能</a> · <a href="#安装与使用">安装与使用</a> · <a href="#许可证与致谢">许可证与致谢</a>
    <br />
    <!-- logo -->
    <img src="icon-readme.png?v=202612062137" alt="PvZ-Portable-Cheat" width="320">
    <br />
    <i>
        这是 <a href="https://github.com/wszqkzqk/PvZ-Portable" target="_blank">PvZ-Portable</a> 的作弊器增强分支，加了一套作弊器和有趣的功能！
    </i>
    <br />
    <br />
    <div>
        <a href="PROJECT.md">了解项目↗</a>&nbsp;&nbsp;
        <a href="#安装与使用">开始游戏!</a>&nbsp;&nbsp;
        <a href="DEVELOPMENT.md">加入开发↗</a>
    </div>
    <br />
</div>

> [!IMPORTANT]
> - **需要游戏素材：** 本仓库不含 PopCap Games 或 Electronic Arts 拥有版权的任何素材（图形、音频、字体）。要运行游戏，你必须提供合法购买的《植物大战僵尸：年度版》中的 `main.pak` 和 `properties/` 文件夹（[Steam](https://store.steampowered.com/app/3590/Plants_vs_Zombies_GOTY_Edition/) / [EA](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies)）。
> - **代码来源：** 游戏引擎部分来自上游 PvZ-Portable 的净室实现，基于公开的社区研究资料（[植物大战僵尸吧](https://tieba.baidu.com/f?ie=utf-8&kw=%E6%A4%8D%E7%89%A9%E5%A4%A7%E6%88%98%E5%83%B5%E5%B0%B8)、[PvZ Wiki](https://wiki.pvz1.com/doku.php?id=home)、[PvZ Tools](https://pvz.tools/memory/)）手工重写，不含来自原始二进制的逆向代码。本分支只在此基础上增加功能，没有修改引擎的净室性质。
> - **非商业与教育用途：** 本项目出于教育目的开发，聚焦跨平台移植、引擎现代化和多架构兼容。它与 PopCap Games 和 Electronic Arts 没有任何关联，也未获其授权或认可。

---

## 本分支相对上游改了什么

所有改动都是在 [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 之上增量完成的，没有重写或替换引擎代码，改动清单见 [PROJECT.md](PROJECT.md)。兼容性方面：

- **存档格式未改动。** 你的 `.v4` 关卡存档与 `users.dat` / `user1.dat` 读写逻辑和上游完全一致，新旧存档都能正常读取，也可以和上游版本互相拷贝。
- **玩法逻辑未改动。** 除作弊与显示功能外，游戏规则、AI、关卡数据都与上游一致，不开作弊器就是原版体验。
- **可以和上游同步。** 改动集中在独立的模块里，不侵入上游的核心玩法代码，上游更新后可以合并进来。

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ 返回顶部</a>
</div>

---

## 作弊器功能

> [!TIP]
> 配置（开关状态、倍速、AI 与 WebDAV 凭据）自动保存到存档目录下的 `cheats.cfg`，下次启动自动恢复，内容没变时不会重复写盘。

**网页控制面板默认开启**，启动游戏后用浏览器打开 `http://127.0.0.1:8730` 即可。

```bash
./pvz-portable                      # 默认：监听 127.0.0.1:8730
./pvz-portable -listen 0.0.0.0      # 允许局域网设备（如另一台电脑）访问
./pvz-portable -webport 9000        # 自定义端口
./pvz-portable -noweb               # 关闭面板（例如端口被占用时）
```

面板实时显示游戏状态：阳光、关卡、波次、僵尸数、植物数、金币、当前场景等。

面板分为六个功能分组，另有 AI 推荐与存档同步：

| 分组               | 内容                                                                                                                                              |
|:-------------------|:--------------------------------------------------------------------------------------------------------------------------------------------------|
| **本局阵容**       | 关卡信息、可选植物（阳光消耗 / 理论 DPS）、僵尸阵容（数量 / 血量 / 速度）                                                                               |
| **辅助显示**       | 血条与数值、标出护盾与头盔、掉头即视为死亡、子弹伤害值、伤害飘字、植物倒计时、弹坑与迷雾倒计时、出怪预测、显示名称、僵尸移速、DPS / 本局累计伤害 / 阳光效率 |
| **资源与种植**     | 自动捡阳光、自动捡金币、无限阳光、种植不消耗阳光、种植无冷却、显示种植冷却                                                                             |
| **战斗**           | 植物无敌、暂停刷怪、游戏倍速（1-32x）、响指只处决僵尸、豌豆换成玉米加农炮子弹                                                                           |
| **立即动作**       | +$1000 金额、清场、清墓碑、一键除雾、灭霸响指、直接通关                                                                                                |
| **AI 推荐阵容**    | 填入 OpenAI 兼容 API，让大模型根据本局数据推荐植物                                                                                                 |
| **存档上传与下载** | WebDAV 单向上传 / 下载存档                                                                                                                        |

### AI 推荐阵容

> [!WARNING]
> Windows 与 WebAssembly 构建不支持（缺少 POSIX socket，网页面板本身也不可用）。安卓端已适配系统的 CA 证书目录，`https://` 接口可正常使用。

在网页面板填入 **OpenAI 兼容**接口的地址、Key 与模型名，点击「生成推荐」，程序会把本局数据发给大模型，返回推荐的植物组合与理由。

- 发送的数据：关卡信息、可选植物、僵尸阵容
- 返回内容：每株推荐植物及理由、整体策略说明，可展开查看模型的思考过程

### 存档上传与下载（WebDAV）

在网页面板填入 WebDAV 地址、用户名与密码，然后用两个按钮单向传输存档：

| 按钮           | 行为                                        |
|:---------------|:--------------------------------------------|
| **上传到云端** | 把本地存档全部推到云端，**覆盖**云端同名文件 |
| **从云端下载** | 把云端存档全部拉到本地，**覆盖**本地同名文件 |

勾选「包含作弊器配置」会把 `cheats.cfg` 一并带上。云端目录不存在时自动创建（默认 `PvZPortable`）。面板会显示本地存档摘要（关卡、金额、通关次数），完成后列出每个文件的处理结果。

> [!TIP]
> - 传输是**整文件覆盖**，不做合并、也不看时间戳。点「上传」就是本地赢，点「下载」就是云端赢——请先想清楚哪边是你要的进度。
> - 游戏在**关卡进行中**时会拒绝操作，避免与游戏自己的存档写入冲突。请先回到主菜单。
> - 下载会替换本机进度，操作前建议先确认云端那份是最新的。

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ 返回顶部</a>
</div>

---

## 支持的平台

| 平台                | 资源与数据位置                                           | 状态                            |
|:--------------------|:---------------------------------------------------------|:--------------------------------|
| **Linux**           | 可执行文件目录（资源）；用户应用数据目录（存档/缓存）         | **完全支持**，含面板与 AI        |
| **Windows**         | 可执行文件目录（资源）；用户应用数据目录（存档/缓存）         | **完全支持**（无面板/AI/WebDAV）  |
| **macOS**           | 可执行文件目录（资源）；用户应用数据目录（存档/缓存）         | **完全支持**，含面板与 AI        |
| **BSD 家族**        | 可执行文件目录（资源）；用户应用数据目录（存档/缓存）         | 支持（已在 FreeBSD 上验证）       |
| **Haiku**           | 可执行文件目录（资源）；用户应用数据目录（存档/缓存）         | *部分可用*（无音乐）              |
| **Android**         | `Android/data/io.github.wszqkzqk.pvzportable/files/**`** | **完全支持**，面板默认开启       |
| **iOS / iPadOS**    | 应用 Documents 目录（通过文件 App / Finder）               | 支持（需侧载未签名 IPA）          |
| **Web (WASM)**      | 浏览器 IndexedDB（存档）；资源在运行时本地加载              | 支持（无面板/AI/WebDAV）          |
| **Nintendo Switch** | `sdmc:/switch/PvZPortable`                               | *实体机可用*（Kenji-NX 启动即崩） |

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ 返回顶部</a>
</div>

---

## 安装与使用

### 向导

- [让 Agent 安装](<#让 Agent 安装>)
- [游戏素材与版本兼容](#游戏素材与版本兼容)
- [桌面端（Linux、Windows、macOS、BSD 等）](#桌面端)
- [Android 端](#Android)
- [iOS / iPadOS 端](<#iOS / iPadOS>)
- [网页端（浏览器 / WebAssembly）](<#网页（浏览器 / WebAssembly）>)

---

### 让 Agent 安装

复制这段提示词给你的 Agent：

```
帮我安装 https://github.com/YuleBest/PvZ-Portable-Cheat 这个项目，并讲一下安装完后该怎么做。
```

### 游戏素材与版本兼容

你需要合法购买的《植物大战僵尸：年度版》中的 `main.pak` 和 `properties/` 文件夹（也可以用解包后的资源文件替代 `main.pak`）。本项目主要针对 **年度版 1.2.0.1073（英文，PopCap 独立发行版）** 设计和测试，推荐使用这个版本。

> [!NOTE]
> 其他官方版本，包括 **Steam 年度版 1.2.0.1096** 和**非英文年度版**（`1.2.0.1093` 德/西/法/意，或基于 1.2.0.1073 的 `1.1.0.1056` 中文版）也完全可玩，玩法机制完全相同。由于这些版本重命名了少量 XML 字符串键，你可能会注意到轻微的界面文字差异，除非生成兼容覆盖文件：
>
> ```bash
> python3 scripts/make-compat-overrides.py "/path/to/main.pak"
> ```
>
> 该脚本会在 `main.pak` 旁边的 `properties/` 目录内生成 `pvz-portable.xml`（用 `-o` 指定自定义输出路径，或用 `--force` 覆盖已有文件）。

### 桌面端

把 `main.pak` 和 `properties/` 文件夹放在与 `pvz-portable` 可执行文件相同的目录中。

游戏按可执行文件所在目录解析只读资源，因此可以在任意工作目录下启动。

> [!NOTE]
> 每个用户的可写文件单独存放在操作系统的标准应用数据目录下的 `io.github.wszqkzqk/PvZPortable` 中：
>
> - **Linux：** `~/.local/share/io.github.wszqkzqk/PvZPortable/`
> - **Windows：** `%APPDATA%\io.github.wszqkzqk\PvZPortable\`
> - **macOS：** `~/Library/Application Support/io.github.wszqkzqk/PvZPortable/`
>
> 在该目录中，游戏维护：
>
> - `userdata/`：玩家存档与关卡中途存档文件。
> - `cache64/`（64 位构建）或 `cache32`（32 位构建）：编译后的动画与定义数据的本地启动缓存，不应跨机器共享；缓存或模式检查失败时会自动重新编译。
> - `registry.regemu`：持久化的游戏设置。
> - `cheats.cfg`：作弊器开关与 AI / WebDAV 配置（本分支新增）。
>
> 启动后浏览器打开 `http://127.0.0.1:8730` 即可使用网页面板。
>

### Android

从 [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases) 下载预编译的 `arm64-v8a` APK（或为其他 ABI 从源码构建）。需要 Android 7.0+。

1. **首次启动：** 安装并打开 APK。未检测到素材时，会自动打开资源导入界面。
2. **导入素材：** 选择以下之一：
   - 包含 `main.pak` 和 `properties/` 的 ZIP 压缩包（位于压缩包根目录，或在单个顶层文件夹内如 `PvZ/main.pak`），或
   - 包含 `main.pak` 和 `properties/` 的目录。
3. 导入完成后点击 **Start Game**。
4. **之后管理数据：** 长按启动器中的应用图标并选择 **Manage Data**，可重新导入资源或导入/导出存档文件。

> [!NOTE]
> - 所有文件都存放在 `Android/data/io.github.wszqkzqk.pvzportable/files/` 下。导入导出使用 Android 存储访问框架（SAF），不需要广泛的存储权限。
> - **网页面板默认开启**，在手机浏览器里打开 `http://127.0.0.1:8730` 即可（安卓无法传递启动参数，所以做成默认开启）。
> - Android 构建通过 SDL3 的触摸转鼠标映射保留了桌面版的 4:3 宽高比和鼠标驱动的交互模型，没有针对移动端重新设计界面。
> - 面板需要 `INTERNET` 权限；本分支已在 Manifest 中加入，旧版本若在安卓上打不开面板，多为此原因。

### iOS / iPadOS

从 [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases) 下载未签名的 IPA，或通过 `ios/build-ios.sh` 构建。需要 iOS 16.4+（`arm64`）。

> [!TIP]
> 1. **侧载 IPA：** 使用 [AltStore](https://altstore.io/)、[TrollStore](https://github.com/opa334/TrollStore) 或 Xcode 配合免费 Apple ID 安装（免费 Apple ID 的签名 7 天后过期，TrollStore 安装是永久的）。
> 2. **复制游戏素材：** 打开 iOS **文件** App（或桌面上的 Finder / iTunes 文件共享），把 `main.pak` 和 `properties/` 文件夹复制到 **PvZ Portable** 的 Documents 目录。

### 网页（浏览器 / WebAssembly）

**在线试玩：** 打开 <https://yulebest.github.io/PvZ-Portable-Cheat/>。

1. 页面只有上传界面，从 ZIP 压缩包或包含 `main.pak` 和 `properties/` 的文件夹加载游戏素材，点击 **Start Game**。
   - 网页版**不托管任何游戏素材**，全部在你的浏览器本地处理，绝不会上传到任何服务器。
   - 存档存放在浏览器 IndexedDB 中，可用界面上的控件以 ZIP 压缩包形式导出或导入。
2. 网页版没有网页面板、AI 推荐与 WebDAV 功能，但作弊显示与快捷键可用。

> [!TIP]
> 想自托管的话：从 [Releases](https://github.com/YuleBest/PvZ-Portable-Cheat/releases) 下载 WASM 压缩包并通过 HTTP 提供服务（例如 `python3 -m http.server`）。由于浏览器安全限制，直接用 `file://` 打开 `.html` 文件无法工作。

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ 返回顶部</a>
</div>

---

## 注意事项

1. **凭据以明文保存。** AI 的 API Key 与 WebDAV 密码会写进存档目录下的 `cheats.cfg`；勾选「同时同步作弊器配置」时，它们还会被上传到你的 WebDAV。

2. **面板默认只监听 `127.0.0.1`。** 用 `-listen 0.0.0.0` 开放局域网后，同网段的任何设备都能访问面板并操作你的游戏。

3. **平台限制。** Windows 与 WebAssembly 没有网页面板、AI 推荐和 WebDAV（缺少 POSIX socket），但作弊显示与快捷键功能正常。

5. **常见坑：`properties/` 可能被打包在 `main.pak` 里面**
    > 有些汉化版或重打包版的游戏目录里**只有 `main.pak` 一个文件**，`properties/` 目录并不存在于文件系统中——它被封在 pak 包内部了。游戏启动时会检查可执行文件同目录下同时存在 `main.pak` 和 `properties/` 目录，缺一个就会报「未找到游戏资源」。
    >
    > 这种情况下需要先解包 `main.pak`，把里面的 `properties/` 提取出来放到 `main.pak` 旁边。推荐使用 [pvz-pak-tool](https://github.com/YuleBest/pvz-pak-tool)（Go 编写，支持解包、打包、交互式浏览和文件搜索）：
    >
    > ```bash
    > # 安装（需要 Go 1.24+）
    > git clone https://github.com/YuleBest/pvz-pak-tool.git
    > cd pvz-pak-tool && go build -o pkt ./cmd/pkt
    > 
    > # 解包 main.pak 到指定目录
    > ./pkt /path/to/main.pak -o extracted/
    > ```
    >
    > 解包后把 `extracted/properties/` 复制到 `main.pak` 所在目录即可。也可以用 `./pkt main.pak` 进入交互式模式，先 `ls` 看包内结构确认 `properties/` 的位置。
    >
    > 注意 `main.pak` 是 PopCap 的 pak 格式（文件内容经 XOR `0xF7` 混淆），普通的压缩工具无法打开。

<div align="right">
    <a href="#PvZ-Portable-Cheat">↑ 返回顶部</a>
</div>

---

## 许可证与致谢

上游版权：Copyright (C) 2026 Zhou Qiankang `<wszqkzqk@qq.com>`

本项目代码采用 [**GNU 宽通用公共许可证 v3.0 或更高版本**](https://www.gnu.org/licenses/lgpl-3.0.html)（`LGPL-3.0-or-later`）授权。完整许可证文本见仓库根目录的 `LICENSE`（LGPL-3.0）和 `COPYING`（GPL-3.0）。代码按「现状」提供，不附带任何形式的担保。本分支的修改同样遵循 LGPL-3.0-or-later。

- **知识产权：**《植物大战僵尸》及所有原始游戏素材归 PopCap Games 和 Electronic Arts 所有。LGPL-3.0-or-later 许可证仅适用于本仓库中的源代码。项目图标和平台标志由上游作者制作，不是 PopCap/EA 的官方素材。
- **PopCap Games Framework：** `src/SexyAppFramework` 的部分内容源自 [PopCap Games Framework](src/SexyAppFramework/LICENSE)，已由社区在 LGPL-3.0-or-later 许可证下重构和现代化：
  
  > *"本产品包含 PopCap Games Framework 的部分内容，© 2005-2009 PopCap Games, Inc. 保留所有权利。(http://popcapframework.sourceforge.net/)。"*

### 致谢

- **PopCap Games** 创作了《植物大战僵尸》并以宽松许可证发布 SexyAppFramework。
- **[@wszqkzqk](https://github.com/wszqkzqk)** 开发了 [PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable)。
- **SDL 团队** 提供 SDL3 和 SDL3_mixer，驱动跨平台的窗口、输入、渲染和音频后端。
- **OpenMPT 团队** 提供 `libopenmpt`，实现精确的 MO3 追踪器音乐播放。
- **OpenSSL 项目** 提供 TLS 实现，用于 AI 与 WebDAV 的 HTTPS。
- 所有社区贡献者和研究者，特别是 [@Headshotnoby](https://github.com/headshot2017) 和 [@Patoke](https://github.com/Patoke) 的奠基性工作。

### 关于本分支

本仓库是 [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 的 fork，只增加作弊器、信息显示、AI 推荐与存档同步功能，不改变引擎的玩法逻辑与存档格式。上游的所有许可证条款和声明同样适用于本分支。如果只需要原版体验，请使用上游项目。
