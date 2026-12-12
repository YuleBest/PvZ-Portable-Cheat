# AGENTS.md

给 AI 编码助手（Claude Code / ZCode 等）的项目操作说明。每次任务开始前先读一遍。

用户级 `~/.zcode/AGENTS.md` 同样适用；本文件优先级更高，冲突以本文件为准。

---

## 项目是什么

`PvZ-Portable-Cheat` 是 [wszqkzqk/PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 的 fork，在其基础上加了**作弊器、信息显示、AI 推荐阵容、WebDAV 存档同步**。

- 上游：C++20 重写的《植物大战僵尸：年度版》跨平台版（SDL3 + OpenGL ES 2.0）
- 本分支：**只做加法**，不改引擎玩法逻辑、不改存档格式
- 仓库已脱离 fork 网络（2026-12），因此**不能直接给上游提 PR**

---

## 环境与工具链

**本机不装编译环境**（用户明确要求），所有编译走 GitHub Actions。

```bash
# 拉产物
gh run download <RUN_ID> -n pvz-portable-android
gh release download <TAG> --pattern 'pvz-portable-linux-static-x86_64'

# 仓库
gh repo view YuleBest/PvZ-Portable-Cheat
```

本地能做的验证只有：

```bash
g++ -std=c++20 -fsyntax-only -Isrc -Isrc/SexyAppFramework src/PvzpLib/Xxx.cpp
```

注意本机**缺 SDL3 头文件**，涉及 `LawnApp.h` 的文件无法完整语法检查（会报 `SDL3/SDL.h` 找不到），这类改动只能靠 CI 验证。`PvzpLib/` 下不依赖 LawnApp 的文件（`HttpClient.cpp`、`WebDav.cpp`）可以本地检查。

---

## 提交与推送规则

1. **commit message 用中文**，身份固定为 `YuleBest <173187511+YuleBest@users.noreply.github.com>`（见 `~/.gitconfig`）。
2. **纯文档/注释改动必须加 `[skip ci]`**，不要浪费 Actions 配额（这个 fork 已因用量被 GitHub 停用过一次）。
3. 需要验证的代码改动正常推送——CI 会自动只跑 **Android + Linux** 两个平台。
4. **不要主动打 tag 发版**，等用户明确要求。
5. 一次 commit 只做一件事，方便以后 rebase 到上游。

---

## 代码改动红线

### 1. Board 成员位置（会破坏存档）

`SaveGame` 的 legacy 原始字节同步区间是 `[&mPaused, Board 末尾]`。

- ✅ 在 `mPaused` **之前**加成员 → 安全
- ❌ 在 `mPaused` **之后**加成员 → 改变区间大小，**老存档全部读取失败**

新增的作弊开关一律放 `LawnApp`（不参与任何原始字节同步）。

### 2. 阵容 JSON 的缓存 key（已踩三次）

`WebControl::PublishState()` 里阵容按 key 缓存，避免每帧重建。key 必须覆盖**所有会改变阵容的输入**，漏一个就是「数值变了但网页还是旧数据」。

当前 key 由三部分组成（`WebControl.cpp` 约 1814 行）：

```cpp
int aLineupKey = gameMode * 10000 + mLevel * 10 + (是否关卡介绍 ? 1 : 0);
int aLineupSlots = mSeedBank->mNumPackets;        // 槽位数
int aLineupShopMask = 商店 9 个植物的拥有位图;      // STORE_ITEM_PLANT_*
```

历史漏项：
- 漏槽位数 → 在戴夫处买槽位升级后网页仍显示 7（升级对话发生在关卡开场，关卡号不变）
- 漏商店购买状态 → 买了机枪射手后阵容里没有，必须重启进程才出现

**以后新增任何影响阵容的因素，必须同时加进 key。**

### 3. 金币单位是「十分之一美元」

`PlayerInfo::mCoins` 存的是**十分之一美元**，界面显示时会乘 10：

```cpp
// LawnApp::GetMoneyString()
int aValue = theAmount * 10;
```

所以外部传入的「显示金额」要 `/ 10` 才能存。已踩过：加 1000 金币实际加了 $10,000。

同理，网页面板和存档摘要里显示的金额必须 `mCoins * 10`，否则比游戏界面小 10 倍。

**注意用词**：面向用户的文案写「金额」（如 `+$1000 金额`），不要写「金币」——后者有歧义（1000 个币 vs $1000）。「自动捡金币」指的是掉落物，保留原词。

### 4. CA 证书必须逐个文件加载

安卓的 `/system/etc/security/cacerts` 用 **BoringSSL 的 subject hash** 命名，OpenSSL 的 `<hash>.<n>` 目录查找认不出来：

```
文件名 5acf816d.0   vs   OpenSSL 算出的 a3418fda
```

更坑的是 `SSL_CTX_load_verify_locations(ctx, NULL, dir)` 对目录**返回 1 但一张证书都没加载**——它只注册查找路径，返回成功不代表能用。

所以 `HttpClient.cpp::LoadCaDirectory()` 一律逐个文件加载，不看目录模式返回值。实测加载 146 张约 0.03s。

### 5. 字形表限制

`Pico129.txt` 只有 808 个字形，**没有「秒」和「钟」**。所以：

- 速度单位用 `格/s`，不能用 `格/秒`
- 阳光效率用 `阳光/min`
- 加新文案前先查字形表：`grep -c "字" properties/Pico129.txt`（解包后才有，见下）

已确认存在：`伤` `害` `阳` `光`。

### 6. 翻译机制

`PvzpStringTranslate` **只处理以 `[` 开头的整串**，必须单独翻译再拼接：

```cpp
auto aTranslated = PvzpStringTryTranslate(std::format("[{}]", theKey));
// 缺失时返回 std::nullopt，回退到原始键名
```

不要把 `[KEY]` 和其他文字拼在一个字符串里传进去。

### 7. 平台条件编译

`WebControl.cpp` / `AiClient.cpp` / `HttpClient.cpp` 都有：

```cpp
#if defined(__EMSCRIPTEN__) || defined(_WIN32)
#define PVZP_XXX_DISABLED 1
#else
#define PVZP_XXX_DISABLED 0
#include <arpa/inet.h>   // POSIX 头只在非 Windows 下引入
#endif
```

**Windows 三平台（MSVC x86/x64、MSYS2）会编译，但不支持面板/AI/WebDAV。** 改动这些文件时别引入 POSIX 专有函数：

- ❌ `strptime`、`timegm`（MinGW 没有）→ 手写 `ParseHttpDate` + `DaysFromCivil`
- ❌ `utime`（MSVC 没有）→ 条件编译 `PVZP_UTIME`，Windows 用 `_utime` + `<sys/utime.h>`
- ❌ 裸 `stat()` 在 MSVC 下是 deprecated（通常仍能编）

访问 `mSeedBank->mNumPackets` 这类成员时，**必须 include 完整定义**（`Lawn/SeedPacket.h`），只有前置声明会报 `member access into incomplete type`——9 个平台全挂。

### 8. 安卓需要 INTERNET 权限

`android/app/src/main/AndroidManifest.xml` 里必须有：

```xml
<uses-permission android:name="android.permission.INTERNET" />
```

没有它 `socket()` 直接失败，网页面板起不来。

### 9. 线程模型

HTTP 线程**只读写 `std::atomic`**，不跨线程触碰游戏对象；所有游戏状态变更在主线程 `LawnApp::UpdateFrames()` 里执行。AI 与 WebDAV 各有独立工作线程。

新增命令的流程：`mPending*`（atomic）← HTTP 线程写入 → 主线程 `exchange` 取走并执行。

**新增一个开关要改的地方**（照 `mShowShieldBars` / `mHeadlessZeroHealth` 这对抄即可）：

1. `LawnApp.h` 加 `bool mXxx` 成员，`LawnApp.cpp` 构造函数里初始化
2. `WebControl.h` 加 `std::atomic<bool> mXxx{false}` 与 `std::atomic<int> mPendingXxx{-1}`
3. `WebControl.cpp` 四处：配置读取（`aKey == "xxx"`）、配置写出（`AddBool`）、`/api/set` 参数解析（`FindIntParam`）、`PollCommands` 里 `exchange` 应用到 `mApp`
4. `WebControl.cpp` 的 `/api/state` 输出、`PublishState` 里的 atomic 反向同步
5. `WebControl.cpp` 的 HTML（`<label class="row">` + `<input type="checkbox" id="xxx">`）、`TOGGLES` 数组、`STATE_KEYS` 映射

漏掉第 3 步任何一处，开关就是「网页能点但游戏没反应」或「改了不落盘」。

---

## 修改内存状态后要同步磁盘

游戏在内存里持有 `mPlayerInfo`（玩家进度）与 `mBoard` 状态，退出时 `LawnApp::WriteCurrentUserConfig()` 会把内存写回磁盘。

**任何从外部改写磁盘存档的操作（WebDAV 下载、手动替换文件）之后，都必须同步内存**，否则退出时旧内存状态会覆盖新文件。

现在 WebDAV 下载后会调 `PlayerInfo::LoadDetails()` 重新读盘。注意：

- 只在确实下载了 `user1.dat` 时才调——`LoadDetails()` 读不到文件会 `Reset()` 清空进度
- 不要调 `ProfileMgr::Load()`——它会重建 profile map，使 `mPlayerInfo` 悬空

---

## 僵尸血量的四个池

`Zombie` 的血量不是一个数，而是四个独立字段，血条按合计显示：

| 字段 | 含义 | 典型初始值 |
|---|---|---|
| `mBodyHealth` | 本体 | 普通 270 |
| `mHelmHealth` | 头盔 | 路障 370 / 铁桶 1100 / 橄榄球 1400 |
| `mShieldHealth` | 护盾 | 铁门 1100 / 报纸 500 / 梯子 150 |
| `mFlyingHealth` | 飞行 | 气球 20 |

**掉头不等于死亡**：`UpdateDamageStates()` 里本体血量低于 `mBodyMaxHealth / 3`（普通僵尸即 90）时掉头，之后是否立刻死取决于 `mBoard->HasLevelAwardDropped()`——关卡前中期掉头后僵尸会带着剩余血量继续走。所以「血条从 60 慢慢降到 0」是原版行为，不是显示 bug。`mHeadlessZeroHealth` 开关让掉头当刻就死。

---

## CI 行为

| 触发 | 构建范围 |
|---|---|
| push main / PR | Android + Linux static |
| 手动 `workflow_dispatch`（默认 `scope=android-linux`） | 同上 |
| 手动 `scope=all` | 全部 9 个平台 |
| **打 tag** | 全部 9 个平台 + Release |

- **Release 只在 tag 时触发**，push main 不会发版。
- Release 正文由 `Build release notes` 步骤生成：tag 注解正文 + 提交列表（时间正序）+ compare 链接。不要改回 `generate_release_notes`（它只对关联 PR 的提交产出内容，本项目直接推 main，会退化成一行 `Full Changelog`）。
- 已知失败不影响产物：`Deploy WebAssembly to GitHub Pages`（Pages 未启用时会失败，已启用则正常）。
- `Publish to AUR` job 已删除（缺 AUR secrets，永远失败），`archlinux/PKGBUILD-AUR` 文件保留但不再被 CI 使用。
- Actions 若被 GitHub 停用（页面横幅 "Workflows are not currently being run on this fork due to the scale of GitHub Actions usage"），**API 的 `actions/permissions` 仍是 `enabled: true`，`workflow_dispatch` 报 `HTTP 422`**——只能由用户在网页点启用，别浪费时间试 API。

---

## 发版流程

```bash
# 1. 确认 main 干净
git status --short

# 2. 写 tag 说明（详细中文，不要一行了事）
git tag -a <上游版本>-cheat.N -F /tmp/tag-message.txt
git push origin <上游版本>-cheat.N

# 3. 等构建完成，核对 Release 的 9 个产物
gh run view <RUN_ID> --json jobs
gh release view <上游版本>-cheat.N --json assets
```

版本号规则：`<上游版本>-cheat.N`（上游版本取当前分叉基点对应的上游 tag，如 `0.3.2-cheat.1`；旧的 `0.3.0-fork.N` 已停用）。上游发新版合并后，N 从 1 重新计数。

**tag push 后构建没触发？** detach 之后 GitHub 的 tag 事件有时不派发。用 `workflow_dispatch` 指向 tag 补触发即可，`github.ref_type` 仍是 `tag`，Release 会正常生成：

```bash
gh workflow run ci.yml --repo YuleBest/PvZ-Portable-Cheat --ref <上游版本>-cheat.N -f scope=all
```

**`Deploy WebAssembly to GitHub Pages` 报「not allowed to deploy due to environment protection rules」？** 说明 `github-pages` 环境又加回了分支限制。已改为不限制（`deployment_branch_policy: null`），若被改回：

```bash
printf '{"deployment_branch_policy": null}' | gh api -X PUT \
  repos/YuleBest/PvZ-Portable-Cheat/environments/github-pages --input -
```

GitHub 的部署分支策略**不支持通配符**，只能逐个名字加，所以别用加规则的方式，直接关掉策略。

**固定签名**：release keystore 在 `~/.android/pvz-portable-release.jks`，凭据在 `~/.android/pvz-portable-release.credentials.txt`。CI 通过 4 个 secrets 注入（`PVZP_KEYSTORE_BASE64` / `PVZP_KEYSTORE_PASSWORD` / `PVZP_KEY_ALIAS` / `PVZP_KEY_PASSWORD`），缺失时自动回退 debug 签名。SHA-256 指纹 `D8:F4:77:ED:...:B1:8F:CC:BC:C3`。

---

## 与上游同步

上游 remote 已固定为 `upstream`。**用户策略：等上游发新版本才合并一次**，不要主动频繁同步。

```bash
git fetch upstream --tags
git log --oneline HEAD..upstream/main      # 看上游带来了什么
git merge upstream/main
```

高冲突文件（我们改动大）：

| 文件 | 冲突风险 |
|---|---|
| `src/Lawn/Board.cpp` / `.h` | 高（800+ 行绘制与统计） |
| `README.md` / `README.en.md` | 高（整篇重写） |
| `.github/workflows/ci.yml` | 中（OpenSSL、Release 日志、触发条件） |
| `src/LawnApp.cpp` / `.h` | 中（作弊开关与参数解析） |
| `src/PvzpLib/*` | 无（全新目录） |

注意上游 tag 与我们可能同名（如 `0.3.0`），自己打同名前先删本地那个。

---

## 测试与验证

**本机是 Wayland 会话，无法用 X11 截图验证游戏内 UI**（`xdotool`/`import` 看不到原生 Wayland 窗口）。所以：

- ✅ API 层验证：`curl http://127.0.0.1:8730/api/state`、`/api/lineup`、`/api/webdav/*`
- ✅ 进程与端口：`ss -ltn | grep 8730`、`ps -eo pid=,comm= | awk '$2 ~ /^pvz-portable/'`
- ❌ 游戏内画面：只能请用户目视确认

**安卓测试机**（PLR110 / Android 17 / KernelSU root + 核心破解）：

```bash
# 资源与存档同目录：/storage/emulated/0/Android/data/io.github.wszqkzqk.pvzportable/files/
# 底层路径 /data/media/0/... ，直接写要 chown 10655:1078、目录 2771、文件 660
# 大文件走 /data/local/tmp 中转再 cp -a（adb shell 写不进 FUSE 限制的 Android/data）
# 面板验证：adb forward tcp:18730 tcp:8730 && curl http://127.0.0.1:18730/api/state
```

核心破解可覆盖不同签名的 APK（已实测：debug 签名包 → release 签名包直接 `install -r` 成功）。但**普通设备换签名必须卸载重装，会丢存档**，所以升级前先 WebDAV 备份。

**测试 WebDAV 时用独立目录**（改 `webdavDir=PVZP_TLS_Test`），别拿真实存档做实验——曾经误覆盖过 `users.dat`，只能按格式重建（玩家名丢失）。测试完删掉测试目录并恢复配置。

---

## 本机安装位置

| 内容 | 路径 |
|---|---|
| 游戏 | `/home/yule/game/pvz/PvZ-Portable/` |
| 可执行文件 | `pvz-portable-linux-static-x86_64`（`main.pak` 是符号链接） |
| 存档 | `~/.local/share/io.github.wszqkzqk/PvZPortable/`（`userdata/`、`cheats.cfg`） |
| pak 工具 | `/home/yule/tools/pvz-pak-tool/pkt` |
| 素材来源 | `/home/yule/game/pvz/年度加强版-windows-汉化/main.pak` |

`main.pak` 是 XOR `0xF7` 混淆的 PopCap pak 格式，普通压缩工具打不开，用 `pkt` 解包：

```bash
/home/yule/tools/pvz-pak-tool/pkt main.pak -o /tmp/pakx   # properties/ 可能封在包内
```

替换可执行文件前先 `cp -p` 备份一份（`*.bak-<版本>`），验证完再删。

---

## 常见错误速查

| 症状 | 原因 |
|---|---|
| `member access into incomplete type 'SeedBank'` | 只前置声明了类就访问成员，补 `#include "../Lawn/SeedPacket.h"` |
| `error:0A000086:SSL routines::certificate verify failed`（安卓） | CA 目录 hash 命名不兼容，逐个文件加载 |
| `Can't locate FindBin.pm`（CI 编译 OpenSSL） | 缺 `perl-FindBin` |
| 网页面板数值不更新 | 阵容缓存 key 漏了新的影响因素 |
| 加 1000 显示成 10000 | 忘了 `mCoins` 是十分之一美元 |
| `<Missing KEY>` 显示在界面上 | 翻译串没单独包 `[KEY]`，或该键在素材里不存在 |
| 文案里的字显示成空白/方块 | `Pico129.txt` 字形表里没这个字 |
| 卸载重装后存档没了 | 安卓存档在 `Android/data/...`，随卸载删除；升级前先 WebDAV 备份 |
| 下载存档后重启进度还是旧的 | 内存里的 `mPlayerInfo` 没重新读盘，退出时被写回磁盘覆盖。下载后要调 `PlayerInfo::LoadDetails()` |
| 豌豆射出的玉米不爆炸、只打到最右侧 | 参数补齐的分支放在了 `Fire()` 末尾的 `else if`，被前面按 `mSeedType` 分派的分支先命中。要在 `AddProjectile` 之后立刻拦截并 `return` |
