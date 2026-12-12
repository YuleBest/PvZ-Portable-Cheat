# PROJECT.md

项目当前开发状况，供想深入了解本项目的人参考。

- **面向用户的功能说明**见 [README.md](README.md)
- **从源码构建、CMake 选项**见 [DEVELOPMENT.md](DEVELOPMENT.md)
- **AI 助手改代码的注意事项**见 [AGENTS.md](AGENTS.md)

---

## 一句话概括

`PvZ-Portable-Cheat` 在上游 PvZ-Portable（完整可玩的跨平台《植物大战僵尸：年度版》重写版）之上，加了一套作弊器、信息显示、AI 推荐阵容与 WebDAV 存档同步。**只做加法**：不改玩法逻辑、不改存档格式、不改上游的核心引擎结构。

当前规模：相对上游 **35 个文件、+7064 行 / −316 行**，61 个提交。

---

## 仓库与版本

| 项 | 值 |
|---|---|
| 仓库 | `YuleBest/PvZ-Portable-Cheat`（已脱离 fork 网络，2026-12） |
| 上游 | [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable)，分叉基点 `3947860`（上游 `0.3.2` 之后） |
| 当前版本 | `0.3.2-cheat.1` |
| 版本号规则 | `<上游版本>-cheat.N`（旧规则 `0.3.0-fork.N` 已停用） |
| 许可证 | LGPL-3.0-or-later（与上游一致） |

版本演进：

| 版本 | 里程碑 |
|---|---|
| `0.3.0-fork.1` | F1-F12 快捷键 + 网页面板（需 `-web` 参数）、血条/伤害/冷却/倒计时/出怪预测、DPS 统计、清场/清墓碑/通关/加金币 |
| `0.3.0-fork.2` | 面板改为默认开启（安卓无法传参）、AI 推荐阵容、WebDAV 存档同步、配置持久化、静态链接 OpenSSL |
| `0.3.0-fork.3` | 安卓 TLS 修复、蘑菇可用性按咖啡豆判定、AI 提示词槽位修复、槽位缓存修复、本局累计伤害 |
| `0.3.0-cheat.4` | 商店购买植物的阵容识别修复、仓库更名、文档重写、Release 自动生成中文日志、CI 平时只跑 Android+Linux |
| `0.3.0-cheat.5` | 加金额的 10 倍单位修复、文档拆分（AGENTS/PROJECT/DEVELOPMENT）、启用 GitHub Pages 并删除 AUR 流程、阳光菇双计时并排显示、首行僵尸血条 clamp、弹坑与迷雾倒计时、护盾分层显示开关、掉头即死开关 |
| `0.3.0-cheat.6` | 一键除雾、灭霸响指、响指只处决僵尸开关、豌豆换玉米加农炮子弹开关、WebDAV 拆成上传/下载两个按钮、修复下载后退出游戏会覆盖存档 |
| `0.3.0-cheat.7` | 更换项目图标、README 与英文文档重写，游戏逻辑无变化 |
| `0.3.2-cheat.1` | 合并上游 0.3.1 / 0.3.2：头文件解耦、雪橇队燃烧修复、空指针与 SharedImageRef 修复、iOS 平台判定恢复、LOW_MEMORY 资源生命周期重做、demo 格式 v8 |

---

## 代码结构

### 新增模块 `src/PvzpLib/`

| 文件 | 行数 | 职责 |
|---|---|---|
| `WebControl.cpp` / `.h` | 1861 + 169 | 网页面板核心：POSIX HTTP 服务端、内嵌 HTML/CSS/JS、全局 atomic 状态与命令队列、`cheats.cfg` 读写、阵容缓存 |
| `AiClient.cpp` / `.h` | 648 + 86 | AI 推荐：递归下降 JSON 解析器、提示词构造、独立工作线程、Markdown 围栏剥离 |
| `WebDav.cpp` / `.h` | 543 + 71 | WebDAV 同步：PROPFIND/MKCOL/PUT/GET/DELETE、mtime 决策、手写 HTTP 日期解析、存档摘要 |
| `HttpClient.cpp` / `.h` | 393 + 41 | 通用 HTTP/HTTPS 客户端：任意方法、chunked 解码、TLS 校验、各平台 CA 加载 |
| `Lineup.cpp` / `.h` | 383 + 38 | 本局阵容数据：植物/僵尸静态属性表、可用性判定、JSON 输出 |

### 修改的上游文件

| 文件 | 改动量 | 内容 |
|---|---|---|
| `src/Lawn/Board.cpp` / `.h` | +854 | 全部 Overlay 绘制、统计记账、阵容接口、四个立即动作 |
| `src/LawnApp.cpp` / `.h` | +112 | 作弊开关成员、面板参数、面板生命周期 |
| `src/Lawn/Zombie.cpp` | +9 | `TakeDamage()` 入口按四池血量差记账实际伤害 |
| `src/Lawn/Projectile.cpp` | +22 | 飞行子弹上方的伤害值 |
| `src/Lawn/SeedPacket.cpp` | +38 | 种子卡片剩余冷却 |
| `src/Lawn/Plant.cpp` | +6 | 无敌：每帧回满血量 |
| `src/Lawn/Coin.cpp` | +26 | 自动捡阳光（出现即收）、自动捡金币 |
| `src/SexyAppFramework/SexyAppBase.cpp` | +1 | 让 `-listen`/`-webport` 识别为带值参数 |
| `CMakeLists.txt` / `vcpkg.json` | +6 | 引入并静态链接 OpenSSL |
| `.github/workflows/ci.yml` | +97 | 静态 OpenSSL 构建、ccache、Release 日志、触发条件 |
| `android/.../AndroidManifest.xml` | +3 | `INTERNET` 权限 |

---

## 架构要点

### 线程模型

```
HTTP 线程 ──写──> std::atomic mPending* ──读──> 主线程 UpdateFrames() ──> 游戏对象
     ↑                                              │
     └────── 读 <── std::atomic WebGameState <──写───┘

AI 推荐    → 独立工作线程（AiClient::WorkerLoop）
WebDAV 同步 → 独立工作线程（mSyncThread）
```

**HTTP 线程绝不触碰游戏对象**，只读写 atomic。所有状态变更在主线程执行。面板每帧 `PollCommands()` + `PublishState()`。

### 状态与配置

- 开关状态：atomic 变量，主线程每帧应用
- 持久化：`savedir/cheats.cfg`（`key=value` 纯文本），内容未变不重复写盘
- 凭据（API key / WebDAV 密码）**明文保存**——用户明确接受此权衡

### 伤害统计

`Zombie::TakeDamage()` 入口计算「四池血量差」（本体/头盔/护盾/飞行）作为实际伤害，记入 `Board` 的 512 槽环形缓冲（500 tick 滑动窗口）。秒杀路径（`DieWithLoot()`）不计入。

统计成员放在 `mPaused` **之前**，因此不进入 legacy 原始字节同步区间，不影响老存档。

### 阵容缓存

`WebControl::PublishState()` 按 key 缓存阵容 JSON。key 必须覆盖所有影响阵容的输入——这是本项目踩坑最多的地方（详见 AGENTS.md「阵容 JSON 的缓存 key」）。

### 单位换算

`PlayerInfo::mCoins` 的单位是**十分之一美元**，界面显示时乘 10。外部接口传入的「显示金额」需 `/ 10`。网页面板与存档摘要统一按显示金额输出。

---

## 平台支持现状

| 平台 | 游戏本体 | 面板 / AI / WebDAV | 备注 |
|---|---|---|---|
| Linux | ✅ | ✅ | 本机实测环境 |
| macOS | ✅ | ✅ | CI 构建通过，未实测 |
| Android | ✅ | ✅ | 真机实测（PLR110 / Android 17），面板默认开启 |
| iOS | ✅ | ✅ | CI 构建通过，需侧载未签名 IPA |
| Windows ×3 | ✅ | ❌ | 无 POSIX socket |
| WebAssembly | ✅ | ❌ | 浏览器环境无 socket |
| Arch Linux | ✅ | ✅ | CI 构建通过 |

---

## CI 与发布

| 触发 | 构建范围 |
|---|---|
| push main / PR | Android + Linux static |
| 手动 `scope=android-linux`（默认） | 同上 |
| 手动 `scope=all` | 全部 9 个平台 |
| 打 tag | 全部 9 个平台 + Release |

- 9 个目标：Linux static、Arch、macOS aarch64、iOS arm64、Android arm64-v8a、MSVC x86/x64、MSYS2 UCRT64、WASM
- Release 正文 = tag 注解正文 + 提交列表（时间正序）+ compare 链接，由 `Build release notes` 步骤生成
- 固定签名：release keystore 通过 4 个 GitHub secrets 注入，缺失时回退 debug 签名
- 已知失败（不影响产物）：GitHub Pages 未启用时 `deploy-wasm-pages` 会失败
- `Publish to AUR` job 已删除（缺 AUR secrets，永远失败）；`archlinux/PKGBUILD-AUR` 保留但不再被 CI 使用

**Actions 用量警示**：本 fork 曾因用量过大被 GitHub 自动停用 workflow（页面横幅提示，API 无法恢复，只能网页点启用）。这是把日常构建收窄到 2 个平台的直接原因。

---

## 与上游的关系

- 上游 remote 已固定为 `upstream`，分叉基点 `3947860`（上游 `0.3.2` 之后）
- 当前上游领先 0 个提交，我们领先 61 个提交
- **同步策略**：等上游发新版本才合并一次，不频繁同步
- 脱离 fork 网络后**不能直接给上游提 PR**，需要时得临时 fork 一次

合并时的高冲突文件：`src/Lawn/Board.cpp`/`.h`、`README.md`/`.en.md`、`.github/workflows/ci.yml`、`src/LawnApp.cpp`/`.h`。`src/PvzpLib/*` 是全新目录，不会冲突。

---

## 已知限制与待办

**功能限制**

- Windows / WASM 无面板、AI、WebDAV
- 出怪预测只能给类型与数量，**行号**在刷怪瞬间才抽取，无法预测
- 秒杀类伤害不计入 DPS 与累计伤害
- 字体缺「秒」「钟」，单位只能用 `格/s`、`阳光/min`
- 直接通关在禅境花园、智慧树、生存无尽下被拒绝

**技术债**

- WebDAV 下载后必须调 `PlayerInfo::LoadDetails()` 重新读盘，否则游戏退出时 `WriteCurrentUserConfig()` 会把内存里的旧存档写回磁盘覆盖刚下载的文件（已修，但这是架构隐患：内存与磁盘双份状态，任何外部改盘的操作都要记得同步内存）

- 阵容缓存 key 是「踩一次补一次」演进出来的，未来新增影响因素仍需人工记得加
- 网页面板是内嵌的字符串 HTML/CSS/JS（1861 行单文件），无构建步骤，改前端体验一般
- `cheats.cfg` 明文存凭据，虽已明确接受，但同步到 WebDAV 时会把密码一起上传（可用 `webdavSyncCheats=0` 关闭）
- iOS / macOS 的面板与 AI 路径未真机实测

---

## 开发与测试方式

**本机不装编译环境**，一切编译走 GitHub Actions。

验证手段：

1. **API 层**（本机 Linux + 安卓真机）：`/api/state`、`/api/lineup`、`/api/webdav/*`、`/api/ai/*`
2. **进程与端口**：`ss -ltn | grep 8730`
3. **游戏内画面**：本机是 Wayland 会话，无法用 X11 截图，只能请用户目视确认

安卓测试机：PLR110（Android 17 / arm64 / KernelSU root + 核心破解）。资源与存档同在 `Android/data/io.github.wszqkzqk.pvzportable/files/`；大文件经 `/data/local/tmp` 中转；面板用 `adb forward` 验证。

具体操作细节见 [AGENTS.md](AGENTS.md)。
