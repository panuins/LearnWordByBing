# AGENTS.md

本文件为 `learnWordsByBing` 项目的人工智能协作指南，供所有 AI 代理与开发者在修改本仓库时遵循。

## 1. 项目概述

`learnWordsByBing` 是一个英语单词学习软件，双端共用同一套业务逻辑：

- 通过必应词典（`https://www.bing.com/dict`，查询接口形如 `https://www.bing.com/dict/search?q=<word>`）抓取单词的音标、释义、例句等信息；
- 将用户查询过的单词缓存到本地 SQLite 数据库中；
- 用户可以复习已查询过的单词，并为每个单词添加、编辑个人注解；
- **桌面端**：C++17 + Qt 6 **Widgets** 构建 UI，**不使用 QML / Qt Quick**；单词内容（音标、释义、例句）统一用 `QWebEngineView` 显示；
- **Android 端**：原生 **Kotlin** UI，单词内容统一用 `WebView` 显示，通过 **JNI** 调用共享的 C++ 核心层，Gradle + 纯 Android NDK 构建；
- **共享核心层**：平台无关的 C++17 库（Bing 请求、HTML 解析、SQLite 缓存、HTML 渲染、数据模型），两端复用同一份实现，避免双端业务逻辑不一致。

`samples` 目录是必应词典真实页面样例，用于分析和验证 HTML 解析规则，请勿修改。

## 2. 工作原则

- 开始前先阅读与本任务相关的现有文件，理解已有结构与约定；不要臆测代码内容。
- 只做与当前任务相关的改动，不重构、不删除、不重写无关文件。
- 保持代码风格与周围代码一致：命名、缩进、文件组织、注释语言（中文注释即可）。
- 优先复用现有模块；新增功能时遵循下方目录与分层约定。
- **修改核心层接口、JNI 桥接、桌面适配层或数据库 Schema 时，必须同步检查双端影响**，保证桌面端与 Android 端行为一致。
- 不提交密钥、Cookie、个人数据或生成的二进制文件（含 `.so`、`.apk`、构建目录）。
- 修改完成后尽量执行构建/测试验证，并如实报告未能验证的部分。

## 3. 目录结构约定

推荐目录结构（后续实现按此演进）：

```text
learnWordsByBing/
├── AGENTS.md                     # 本文件
├── CMakeLists.txt                # 桌面端顶层 CMake 配置
├── CMakePresets.json             # 桌面端构建预设（可选）
├── cmake/                        # CMake 辅助模块、查找脚本
├── src/
│   ├── core/                     # 共享 C++17 核心，平台无关，禁止依赖 Qt / Android SDK
│   │   ├── network/              # Bing 请求构造、HTTP 客户端抽象、错误处理
│   │   ├── parser/               # HTML 解析与数据模型转换
│   │   ├── database/             # SQLite 访问、Schema、迁移
│   │   ├── model/                # 数据结构（Word、Definition、Note 等）
│   │   ├── render/               # 生成供 WebEngine/WebView 显示的完整 HTML
│   │   └── platform/             # 平台能力抽象接口（路径、日志、HTTP、音频 URL 注入点）
│   ├── desktop/                  # 桌面端（Qt 6 Widgets）
│   │   ├── main.cpp              # 程序入口
│   │   ├── adapter/              # core 与 Qt 的类型转换、异步任务封装
│   │   └── ui/                   # Qt Widgets 界面（.h/.cpp/.ui）
│   │       └── resources/        # 图标、qrc 等资源
│   └── android/                  # Android Gradle 工程（Kotlin UI + JNI）
│       ├── settings.gradle.kts
│       ├── build.gradle.kts
│       ├── gradle.properties
│       └── app/
│           ├── build.gradle.kts  # 配置 externalNativeBuild / CMake / NDK
│           └── src/main/
│               ├── kotlin/       # Kotlin UI、ViewModel、JNI 封装
│               ├── cpp/          # JNI 桥接（仅类型转换与线程调度）
│               │   └── CMakeLists.txt  # 编译 core + JNI 为 .so
│               ├── res/          # 布局、字符串、主题资源
│               └── AndroidManifest.xml
├── tests/                        # core C++ 单元测试、桌面适配层测试
├── samples/                      # Bing 页面样例等参考资料（只读）
└── docs/                         # 设计与使用文档
```

新增文件时放入对应职责目录；禁止把网络、解析、数据库和界面逻辑混写在同一个类中。

## 4. 架构与职责边界

### 4.1 共享核心层（`src/core`）

- 只依赖 C++17 标准库与 SQLite C API；**不得包含 Qt 头文件、JNI 头文件或 Android SDK 头文件**。
- **network 层**：负责 Bing 查询 URL 构造、User-Agent、超时与重试策略、错误分类；HTTP 传输通过 `platform` 中注入的接口完成，核心层不直接依赖具体网络库。请求失败、HTTP 非 2xx、页面结构变化都要能向上传递明确错误。
- **parser 层**：将必应词典返回的 HTML 解析为结构化数据（单词、英美音标、发音链接、词性、释义、例句等）。解析规则集中管理，避免散乱的正则匹配。网络层不解析 HTML；解析层不访问网络。
- **model 层**：轻量纯数据结构，字符串统一使用 UTF-8 `std::string`。字段包含但不限定于：单词、音标、释义、例句、最后更新日期、个人注解。
- **database 层**：唯一允许执行 SQL 的地方。使用 SQLite C API，SQL 使用占位符绑定参数，杜绝字符串拼接 SQL；负责建表、索引、事务、版本迁移与连接管理。数据库文件路径由平台注入，核心层不硬编码路径。
- **render 层**：将解析结果生成为完整 HTML 文档字符串（音标、释义、例句、音频播放入口），两端 Web 视图加载同一份 HTML；不依赖 `QWebEngineView` 或 Android `WebView` API。
- **platform 层**：定义路径、日志、HTTP 客户端、音频 URL 解析等抽象接口，由桌面端与 Android 端各自实现并注入。

### 4.2 桌面端（`src/desktop`）

- **adapter 层**：把 core 的 UTF-8 字符串/结构体转换为 Qt 类型（`QString` 等），把核心层异步结果通过信号槽交给 UI；不写 SQL、不做 HTML 解析、不发网络请求。
- **ui 层**：只使用 `QWidget` 及其子类构建界面（含 `.ui` 文件），单词内容统一通过 `QWebEngineView` 显示；**禁止引入 QML / Qt Quick**。只负责展示与交互，通过 adapter 调用 core；禁止在 UI 代码中直接写 SQL 或直接发网络请求。

### 4.3 Android 端（`src/android`）

- **Kotlin 层**：原生 UI（Views/Compose）配合 ViewModel 管理状态，单词内容统一通过 `WebView` 显示；用协程/Flow 调用 JNI 封装并更新界面，禁止阻塞主线程。UI 层不写 SQL、不解析 HTML。
- **cpp/JNI 层**：只做 `jstring` 与 UTF-8 `std::string` 等类型转换、异步回调与线程切换；**业务逻辑不得写进 JNI 层**。JNI 接口集中封装在少数 Kotlin 类中，不散落调用。
- **构建方式**：Gradle + 纯 Android NDK；`app/build.gradle.kts` 通过 `externalNativeBuild.cmake` 指向 `app/src/main/cpp/CMakeLists.txt`，由该 CMake 编译 `src/core` 与 JNI 代码为 `.so`。核心层不依赖 Qt，Qt 仅用于桌面端。
- HTTP 实现由平台注入：桌面端使用 `QNetworkAccessManager`；Android 端优先使用 Kotlin 侧 HTTP 客户端（如 `HttpURLConnection`/OkHttp）经 JNI 回调注入 core，避免在 NDK C++ 中引入额外平台库。

### 4.4 通用策略

- 缓存策略：同一天同一单词最多请求一次；复习时不更新缓存；手动查询或刷新时再判断是否更新；页面远程图片不缓存（图标替换为应用内资源）；音标文本 JSON 存入 `cache.db`；音标音频自动缓存，例句音频/视频不缓存。
- 用户注解与复习数据由 `userdata.db` 管理，与可重新抓取的 `cache.db` 分离。
- 单词页面内容以必应词典页面的内容块为基础：core 负责提取/清洗/重写（去除无关跳转与非必要媒体、替换图标与内部查词链接），桌面用 `QWebEngineView`、Android 用 `WebView` 显示；为支持原页面的换页、折叠/展开、音频播放等交互，两端 Web 视图启用 JavaScript，但必须限制导航与资源加载（仅允许应用内 `wordhelper:` 查词链接与受控本地/必应音频资源）。

## 5. 编码约定

- **core 层**：C++17，仅标准库 + SQLite C API + 注入的平台接口；字符串统一 UTF-8 `std::string`；跨线程传递的数据使用值传递或加锁保护。
- **桌面端** C++ 遵循 Qt 风格：类名大驼峰，变量/函数名小驼峰，成员变量可加 `m_` 前缀并与现有代码保持一致；`QString` 与 UTF-8 之间显式转换（`QString::fromUtf8` / `toUtf8`）。
- **Android 端** Kotlin 遵循官方编码规范：类名大驼峰、函数/变量名小驼峰；异步使用协程/Flow；JNI 调用集中在封装类内。
- 所有对外接口、数据库字段和解析字段都要有清晰命名；复杂逻辑应有简短中文注释说明意图。
- 数据库写入使用事务；网络、文件与数据库操作全部异步或放入工作线程，避免阻塞 UI 线程（桌面主线程 / Android 主线程）。
- 日志统一走 core 的日志抽象：桌面适配到 `qDebug()/qWarning()/qCritical()`，Android 适配到 Logcat；不要输出用户隐私或完整页面内容。
- 不硬编码数据库与音标文件路径：桌面端使用 `QStandardPaths::AppDataLocation` 等 Qt 标准路径；Android 端使用应用私有目录（如 `Context.filesDir`），由平台层注入 core 并在运行时创建目录。

## 6. SQLite 设计约定

- 数据库分为两个文件 `cache.db`、`userdata.db`。
- `cache.db` 为数据缓存，包含单词的释义、例句等可重新抓取的内容，以及请求日期记录；音标文本以 JSON 存储在 `cache.db`，不单独写音标 JSON 文件。
- `userdata.db` 为用户数据，仅保存用户注解及其元数据与复习数据（复习计划、复习记录）；不保存收藏、查询次数、查询时间；不得因缓存重建而丢失。
- 主键与外键约束要明确，单词字段建立唯一索引，查询历史建立时间索引。
- 时间统一使用 ISO 8601 UTC 格式（如 `2026-11-28T10:00:00Z`）。
- Schema 变更必须提供可重复执行的迁移逻辑（如 `user_version` 版本号），两个库各自管理版本；迁移幂等，不得破坏用户已有数据与注解。

## 7. 构建与验证

桌面端（顶层 CMake）：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Android 端（Gradle 工程）：

```bash
cd android
./gradlew :app:assembleDebug
./gradlew :app:testDebugUnitTest
```

- 桌面端 `CMakeLists.txt` 通过 `find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network WebEngineWidgets ...)` 引入依赖，并按需启用 `AUTOMOC`/`AUTOUIC`/`AUTORCC`；**不要引入 Qml/Quick 组件**。
- Android `app/build.gradle.kts` 明确声明 NDK 版本、CMake 版本、`minSdk` 与 `externalNativeBuild`；`app/src/main/cpp/CMakeLists.txt` 把 `src/core` 编译为库并链接进 JNI `.so`。
- core 单元测试不依赖 Qt 或 Android SDK；Qt Test 仅用于桌面适配层/UI；Android Kotlin 单元测试不依赖真机与真实网络。
- 新增源文件后及时更新对应 `CMakeLists.txt` 或 Gradle/CMake 配置。
- 新增第三方 C++ 依赖（如 HTML 解析库、SQLite amalgamation）必须同时给出桌面 CMake 与 Android NDK CMake 两种接入方式，并说明许可证；core 单元测试不得依赖真实网络。当前确定的依赖清单、许可证与接入方式见 `docs/design.md` 第 10 节。
- 修改解析规则时，用 `samples/jade.html` 作为输入样例验证；修改数据库 Schema 时补充迁移测试。

## 8. 缓存策略

- 同一天同一个单词只发送一次请求，当天用户再次查询直接使用缓存，用户手动进行刷新时再次发送请求；请求日期记录在 `cache.db` 的请求记录表中（UTC 日期）。
- 用户复习的时候不自动更新缓存。
- 用户再次手动查询或点击刷新时再判断是否更新缓存（仍受每日一次限制）。
- 图片不做远程缓存：页面中的原始远程图片地址不写入缓存；页面图标替换为应用内资源（桌面 `qrc`，Android `appassets`/本地资源映射），词头音标音频使用本地缓存文件优先。
- 音标文本缓存到 `cache.db`（JSON）；音标音频文件自动缓存到应用缓存目录，例句音频与视频不缓存且不在页面中保留播放控件/媒体标签。

## 9. 与 AI 协作的方式

- 收到功能需求时，先给出简要实现计划，再动手修改；需求不明确时先提问确认。
- 分步实现、小步提交式验证，避免一次引入大量未经测试的代码。
- 涉及 core 接口、JNI、桌面适配层或数据库 Schema 的改动，需同时说明对桌面端与 Android 端的影响。
- 如需新增依赖（第三方 HTML 解析库等），先说明理由与许可证，并在 CMake 中明确声明。
- 提交前自检：桌面构建与测试、Android 构建与测试是否通过，文档/注释是否需要同步更新。
