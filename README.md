# mydiary · 心屿日记

心屿日记（SoulHarbor）是一款基于 C++20、Qt 6 Widgets 和 SQLite 的桌面及 Android 日记应用，使用 Drogon 服务端提供联机交换。两端共用日记数据结构，并各自在本机保存私人日记。

- 日记与心情日历，支持常用心情和自选 Emoji。
- 可切换留白、单横线、方格和点阵纸张。
- 时间胶囊在客户端加密标题和正文，到期后向密钥服务申请拆封。拆封后可以回信，并导出《时光回响》双栏长图。
- 桌面版提供姜饼人挂件、本机随手记和专注计时。
- 手账工作台支持便签、贴纸、图片、绘制、多步撤销与重做和 PNG 导出。
- 内置三种可叠加的环境音，以及火漆与便利贴音效。
- 年度情绪光谱和月度心灵小报在本机使用日记元数据生成。
- 心灵交换屋支持好友邀请码、按心情匿名匹配、轮流投递日记、彩色便利贴和归档。WebSocket 提醒新信和书写状态，断网时可先把投递存入本地发件箱。

## 项目结构

| 目录 | 内容 |
| --- | --- |
| `client/assets/` | 主题图片、界面和应用图标 |
| `client/platform/android/` | Android 应用清单和启动图标 |
| `client/src/platform/` | 桌面和移动端的布局选择 |
| `client/src/companion/` | 姜饼人桌面窗口、随手记和专注计时 |
| `client/src/audio/` | 环境音循环、音量和操作音效 |
| `client/src/models/` | 日记数据模型 |
| `client/src/database/` | 本地 SQLite 日记存储 |
| `client/src/network/` | HTTP 请求、WebSocket、离线发件箱和胶囊密钥托管 |
| `shared/crypto/` | Qt 与 Drogon 共用的 OpenSSL AES-GCM 封装 |
| `client/src/views/` | 日记、手账、日历和交换屋界面 |
| `server/src/controllers/` | 访客注册与交换日记接口 |
| `server/src/middleware/` | Bearer Token 验证 |
| `server/src/common/` | API 基础工具、密钥库接口和匿名交换 AC 自动机 |
| `server/tests/` | HTTP 和 WebSocket 集成测试 |
| `server/bench/` | Drogon C++20 协程负载生成器和本地压测流程 |
| `client/tests/` | 同步集成测试与手账画布历史测试 |
| `scripts/` | Drogon 构建与安装脚本 |

服务端的运行配置和 SQLite 建表脚本分别位于 `server/config.json` 和 `server/schema.sql`。

## 构建桌面版

需要支持 C++20 的编译器、CMake 3.21 或更高版本，以及 Qt 6.5+ 的 Widgets、Sql、Network、WebSockets、Multimedia 和 QSQLITE 驱动。构建还需要 OpenSSL 1.1.1 或更新版开发库。配置时让 CMake 找到 Qt 和 OpenSSL。

```sh
cmake -S client -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

单配置生成器通常把可执行文件放在 `build/`，Visual Studio 等多配置生成器放在 `build/Release/`。可执行文件名为 `soulharbor`，在 Windows 上为 `soulharbor.exe`。

日记数据默认存放在系统的应用数据目录。源码构建会继续读取项目 `soul-harbor/data/` 里的既有日记库。也可通过 `SOUL_HARBOR_DATA` 指定本地目录。

在桌面上设置 `SOUL_HARBOR_MOBILE_PREVIEW=1` 可用 390 × 844 的窗口体验移动布局。

## 构建 Android 测试版

准备同版本的 Qt 桌面和 Qt Android kit，以及与所用 Qt 版本匹配的 Android SDK、NDK 和 JDK。构建 ARM64 需要带 Qt WebSockets 和 Qt Multimedia 的 Android arm64-v8a kit。交换屋 HTTPS 和时间胶囊需要对应 ABI 的 OpenSSL 3 动态库及头文件，可使用 [Android OpenSSL](https://github.com/KDAB/android_openssl) 的 `ssl_3/` 目录。

```sh
"$QT_ANDROID/bin/qt-cmake" -S client -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DQT_HOST_PATH="$QT_DESKTOP" \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
  -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DSOULHARBOR_ANDROID_OPENSSL_DIR="$ANDROID_OPENSSL/ssl_3"
cmake --build build-android --target apk
```

APK 位于 `build-android/android-build/build/outputs/apk/`。应用包名为 `app.soulharbor.diary`，最低 Android 9。私人日记保存在应用的本地数据目录。用 x86_64 模拟器时，选择 Qt Android x86_64 kit。

## 桌面挂件和时光回响

- 从桌面侧栏打开「姜饼人桌面挂件」后，主窗口会收起。点击姜饼人可把一句心情存进本机日记。右键菜单提供 15、25、45 分钟的专注计时，结束时显示热可可。右键选择「返回主窗口」或按 Esc 可恢复主界面。计时在应用运行期间继续，显示器边角位置与置顶效果由系统窗口管理器支持。
- 已拆封的时间胶囊提供「给过去的自己回信」。一封原信可保存一封回信，支持修改和选择心情 Emoji。回信保存在本地，删除原信会同时删除对应回信。加密原信仍沿用密钥服务读取流程。
- 「预览长图」把原信和当前回信排成两栏，在预览里可导出 PNG。预览包含正文。如果只想分享选段，可以先在相应的文本框选中文字。手机布局纵向显示原信和回信，导出的图片仍保留两栏。

## 手账撤销与重做

在手账工作台使用「撤销」和「重做」，桌面端也可使用 `Ctrl+Z` 和 `Ctrl+Y`。一次拖动结束后记为一步，选择多个元素一起拖动或删除时也记为一步。缩放、旋转、调整图层、插入元素、编辑便签、画笔与橡皮擦都可回退。画布在内存中保留最多 100 步。重新载入手账或切换日期会重新开始记录，「保存手账」会把当前画布写入日记库。

## 烘焙屋声音

顶部的「声音」可独立开启或叠加壁炉柴火、窗外细雨和咖啡馆翻书声。「暂停环境音」关闭当前三条音轨。音量和操作音效开关会保留，环境音每次启动时由用户开启。成功封存时间胶囊时播放火漆声，便利贴成功存入发件箱时播放摩擦声。音效默认关闭。Android 切到后台时暂停播放。

五段音频都是项目内置的本地素材。可用 Python 3 和 NumPy 从 `scripts/generate-soundscape.py` 重新生成 WAV，无需下载声音文件。

## 年度情绪光谱与月报

从「我的日记 → 情绪光谱」打开。年度视图按月排出全年日期，支持闰年和切换年份。选择任意一天可看到当天的记录数和最后一次填写的心情。空白日、只有文字记录和自选 Emoji 使用不同色块。

本机按 UTC+08:00 的月份生成报告，应用运行中跨月会自动生成，关机或离线跨月会在下次启动补齐。报告按日记所选的日期统计不同的记录日，以每天最后一次填写的心情统计最常出现的 Emoji，并保留并列结果。最晚写作时刻按实际写入的日期和本地钟表时间计算。当前月显示实时统计，以往月报保存于本地 SQLite。历史记录修改后会更新对应的报告。统计包含已封存信件的日期和心情元数据，纯手账页面不计入日记天数。

## 联机服务

### Docker Compose 部署

安装 Docker Engine 和 Compose v2 后，在项目根目录运行以下命令。

```sh
docker compose up --build -d --wait
curl -fsS http://127.0.0.1:8080/api/v1/time
```

镜像在构建阶段编译固定版本的 Drogon 和 C++20 服务端，运行阶段使用非 root 用户。端口默认映射到宿主机的 `127.0.0.1:8080`，可设置 `SOULHARBOR_PORT` 改用其他本机端口。Compose 的 `exchange-data` 卷同时保存 SQLite 和胶囊主密钥。更新镜像或运行 `docker compose down` 后，这两份数据仍保留在卷内。

默认的 HTTP 入口可供本机交换屋和云端校时使用。如果需要通过 Docker 端口转发使用加密时间胶囊，Drogon 通常会看到来自网桥的连接，因此需启用 HTTPS。可复制 `server/config.json` 并只读挂载到容器的 `/opt/soulharbor/config.json`，保留端口 8080 的内部健康检查，另外添加 HTTPS 监听器并发布对应端口。Drogon 的 HTTPS 监听器需要 `https: true`、`cert` 和 `key`，证书与私钥由服务 UID 10001 读取，证书须受客户端信任。

### 原生 Linux 构建

在 Linux 或 WSL 中，使用 C++20 编译器、CMake 3.21+、启用了 SQLite 的 Drogon 1.9.13+、SQLite 3.38+ 和 OpenSSL 开发库。可以用 [安装脚本](scripts/setup-drogon.sh) 在 Debian 或 Ubuntu WSL 中构建 Drogon。脚本默认安装到 E 盘的 `Dev/Drogon/install`。

```sh
bash scripts/setup-drogon.sh --install-deps
```

下面使用该安装目录。

```sh
cmake -S server -B server/build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/mnt/e/Dev/Drogon/install
cmake --build server/build --parallel
./server/build/soulharbor-server server/build/config.json
```

默认监听 `0.0.0.0:8080`，交换数据存放在配置文件同目录的 `data/exchange.sqlite`。配置与 `schema.sql` 一起复制到构建目录。本机联调可通过 `http://127.0.0.1:8080` 连接。跨机器使用时，通过 HTTPS 反向代理接入，并将服务监听限制在代理可访问的网络范围。代理需在 `/api/v1/exchange/events` 上透传 WebSocket Upgrade 和 Authorization 请求头。

打开「心灵交换屋」，在「连接设置 → 服务器」填写地址。也可以在桌面端启动前设置 `SOUL_HARBOR_SERVER_URL`。远程地址使用 HTTPS，本机回环地址支持 HTTP。用 USB 调试或模拟器时，可以运行 `adb reverse tcp:8080 tcp:8080` 让 Android 客户端通过默认的回环地址连接开发机器上的服务端。

1. 在连接设置中点击「测试账号 A」，创建好友本并复制六位邀请码。
2. 切换到「测试账号 B」，输入邀请码加入。A 先投递，B 收到后可以回信。双方都可以留下便利贴。
3. 任一方合上本子后，双方仍能回看。匿名流程中，A 和 B 选择同一心情，依次点击匹配即可进入另一个交换本。

两个访客身份保存在本机，并按服务器地址区分。Windows 使用 DPAPI 保存访客凭证，Linux 使用仅当前用户可读写的文件。邀请码有效期为 24 小时，未匹配的队列位置有效期为 15 分钟。

### 实时通知和离线发件箱

- 投递、回合变更和历史记录由 HTTP 与 SQLite 处理。WebSocket 在提交成功后向各成员的客户端通知变更，客户端按消息游标拉取正文，这样重连后也能补收。服务端推送只包含交换本和消息元数据。书写提示为短时状态，未读信件的阅读进度保存在当前设备。
- 点击投递后，客户端先把内容和唯一的 `client_msg_id` 写入本地 SQLite 的 `sync_outbox`，信纸上立即显示「待同步」。同一本按入队顺序补发，每条日记仍遵守服务端的回合规则。已加载过的交换本保留本地列表和回合快照，历史正文通过 HTTP 加载。
- 网络错误和服务端临时故障触发带随机抖动的指数退避。重试把同一个 `client_msg_id` 作为 HTTP `operationId` 发送。服务端幂等回复后，客户端在读到权威历史时清理本地待确认记录。交换本归档或回合变化造成拒绝时，客户端保留正文并显示原因。
- WebSocket 使用 Bearer 握手、带随机 nonce 的应用层 Ping/Pong 和退避重连。连接不可用时，打开交换屋仍可通过 HTTP 刷新。发件箱按服务地址和访客身份隔离，切换访客后，该访客的发件箱会在切回时继续同步。

### 加密时间胶囊

新信件的标题和正文在 Qt 客户端用随机 AES-256-GCM 密钥与随机 nonce 加密。SQLite 保留密文、拆信日期和领取凭证。客户端经 HTTPS 上传密钥和日期，Drogon 按 UTC+08:00 的日期零点判断是否释放。密钥库使用每封信独立的领取凭证，因此拆信日期可跨越访客账号的有效期。

服务端只收到密钥和托管元数据。密钥在服务端 SQLite 中由独立的主密钥再次加密。托管服务掌握释放密钥的权力，仍属于受信任的一方。生产环境使用 HTTPS。若由本机反向代理终止 TLS，代理通过回环地址连接 Drogon，密钥接口只接受 TLS 或回环请求。

- 默认主密钥文件与数据库并列，例如 `data/exchange.sqlite.capsule-key`。可通过服务端配置的 `capsule_master_key_file` 指定另一个文件，权限须限制在当前用户。备份数据库时保留对应的主密钥。已有胶囊而主密钥丢失时，服务拒绝启动。
- 封存和拆读需要联网。断网封存失败时保留当前编辑内容，恢复网络后可重试。已拆封的新信仍以密文保存，再次读取会连接原密钥服务。
- 本地列表会显示封存日期等公开于该设备的元数据。加密标题和正文在拆封后可读，本地搜索不会匹配加密内容。旧胶囊沿用云端校时与原有存储格式。

### 匿名交换词库

Drogon 启动时加载 `anonymous-words.txt`，构建 Aho–Corasick 自动机。词库使用 UTF-8，每行一个字面短语，支持空行和以 `#` 开头的注释。匹配忽略 ASCII 大小写，中文按 UTF-8 字面匹配。可在配置中通过 `anonymous_word_file` 指定自定义路径，改动后重启服务。

命中词库的匿名日记和便利贴会在写入前返回 422。回合和历史不变，客户端保留未投递的正文供取回。好友本允许自由书写。词库是一组可维护的字面规则，覆盖范围取决于维护的短语。

### 联机测试

构建后可运行下面的测试。它会在本机启动临时服务，使用单独的数据库验证双人联机流程。

```sh
python3 server/tests/test_exchange.py server/build/soulharbor-server
# 实时接口测试需要 Python websockets 14+
python3 server/tests/test_realtime.py server/build/soulharbor-server
# 加密托管测试需要 Python cryptography
python3 server/tests/test_privacy.py server/build/soulharbor-server

cmake -S client -B build -DSOULHARBOR_BUILD_TESTS=ON
cmake --build build --target soulharbor-sync-test
./build/soulharbor-sync-test server/build/soulharbor-server
cmake --build build --target soulharbor-scrapbook-test
QT_QPA_PLATFORM=offscreen ./build/soulharbor-scrapbook-test
cmake --build build --target soulharbor-mood-test
./build/soulharbor-mood-test
```

### 匿名匹配与投递压测

先按原生 Linux 构建章节配置 Drogon，再启用负载生成器。

```sh
cmake -S server -B server/build -DCMAKE_BUILD_TYPE=Release \
  -DSOULHARBOR_BUILD_BENCHMARK=ON
cmake --build server/build --parallel
python3 server/bench/run.py \
  --server server/build/soulharbor-server \
  --loadgen server/build/soulharbor-loadgen
```

C++20 协程负载生成器为每个并发客户端建立一条 HTTP 长连接，每条连接同时发送一个请求。测试脚本逐场启动仅监听回环地址的服务，并使用独立的临时 SQLite。夹具预置测试账号，建立连接后开始计时，账号准备与测后校验均在计时之外。

- 匿名匹配每轮发送 12,000 次同心情入队请求，每个账号入队一次。测试结束后校验 6,000 本配对结果。
- 投递每轮发送 32,768 封正文约 250 字节的日记。每本匿名交换本由两位成员交替发 16 封，不同交换本并发推进。测试结束后校验写入数、发信顺序和剩余回合。

2026-12-15 本机 Linux 回环实测环境为 Debian 13 x86-64，AMD EPYC 9V45，执行环境可见 9 个逻辑 CPU。服务与负载生成器在同一环境，使用 GCC 14.2 Release、Drogon 1.9.13、SQLite 3.46.1 WAL、两个 HTTP I/O 线程和一个 SQLite 连接。每组跑 3 轮，下表取三轮各指标的中位数。QPS 为通过校验的响应数除以该轮耗时，P99 从每个已完成 HTTP 请求的往返时间计算。

| 并发连接 | 匿名匹配 QPS | 匿名匹配 P99 | 投递 QPS | 投递 P99 |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 7,899 | 0.34 ms | 9,088 | 0.24 ms |
| 8 | 13,980 | 0.99 ms | 28,078 | 0.71 ms |
| 32 | 14,051 | 5.26 ms | 24,778 | 2.61 ms |

共完成 402,912 个计时请求，HTTP、配对和回合校验均通过。这里测量的是原生 Linux 的同机 HTTP 路径。容器转发、TLS、广域网和 WebSocket 订阅客户端未纳入此次测量。

### API

| 方法 | 路径 | 用途 |
| --- | --- | --- |
| POST | `/api/v1/auth/guest` | 创建访客并返回 Bearer Token |
| GET | `/api/v1/time` | 获取 UTC 毫秒时间戳 `utcMs` |
| POST | `/api/v1/capsules/{id}/seal` | 以 `claim`、`key` 和 `unlockOn` 托管密钥 |
| POST | `/api/v1/capsules/{id}/release` | 验证领取凭证 `claim` 与服务端时间，再返回密钥 |
| POST | `/api/v1/exchange/create` | 创建好友本，接受可选的 `operationId` |
| POST | `/api/v1/exchange/join` | 用请求中的 `code` 加入好友本 |
| GET | `/api/v1/exchange/books` | 列出交换本和每本最新的对方日记 ID |
| WS | `/api/v1/exchange/events` | 接收 `changed` 通知和 `typing` 提示 |
| POST / GET / DELETE | `/api/v1/exchange/match` | 按 `mood` 排队、查看状态、取消等待 |
| POST | `/api/v1/exchange/{id}/entries` | 投递 `body`，并推进回合 |
| GET | `/api/v1/exchange/{id}/messages?after=0` | 读取日记和便利贴，下一页使用返回的 `cursor` |
| POST | `/api/v1/exchange/notes` | 用 `bookId`、`body`、`color` 粘贴便利贴 |
| POST | `/api/v1/exchange/{id}/archive` | 归档交换本 |

交换接口需要 `Authorization: Bearer <token>`。日记和便利贴投递均带一个 32 位小写十六进制 `operationId`，重试时复用它以避免重复提交。颜色可用 `peach`、`sage`、`cream` 或 `lilac`。

## 许可证

本项目使用 [MIT License](LICENSE)。
