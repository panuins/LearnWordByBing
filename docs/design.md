# learnWordsByBing 设计文档

## 1. 目标与范围

实现一个英语单词学习软件：查询必应词典获取单词信息，本地缓存查询结果，支持按艾滨浩斯遗忘曲线复习历史单词，并允许添加个人注解；用户可将已查单词加入"背诵计划"，以试题方式进行背单词，并通过"设置"页配置出题方式。

- 桌面端：C++17 + Qt 6 Widgets（不使用 QML / Qt Quick），单词内容用 `QWebEngineView` 显示。
- Android 端：Kotlin 原生 UI，Gradle + 纯 Android NDK，通过 JNI 调用共享 C++ 核心层，单词内容用 `WebView` 显示。
- 共享核心层：平台无关 C++17 库，负责必应请求、HTML 解析、SQLite 缓存、音标音频缓存、HTML 渲染、复习调度；不依赖 Qt、JNI 或 Android SDK。

设计约束详见根目录 `AGENTS.md`。`samples/jade.html` 是必应词典页面样例，仅作解析规则验证输入。

## 2. 总体架构

```text
桌面端 (Qt Widgets)                       Android 端 (Kotlin)
┌──────────────────┐                      ┌────────────────────┐
│ ui: QWidget +    │                      │ UI / ViewModel +   │
│ QWebEngineView   │                      │ WebView            │
├──────────────────┤                      ├────────────────────┤
│ adapter/         │                      │ JNI 封装 (Kotlin)  │
│ 信号槽 + 类型转换 │                      ├────────────────────┤
└────────┬─────────┘                      │ cpp/ JNI 桥接      │
         │ 直接链接                        │ (转换/线程切换)    │
         │                                └─────────┬──────────┘
         └────────────────┬────────────────────────┘
                          ▼
          ┌───────────────────────────────────┐
          │ src/core (C++17，平台无关)         │
          │ network / parser / database /     │
          │ model / render / scheduler / quiz │
          │ platform 抽象接口                  │
          └───────────────────────────────────┘
                          ▲ 注入实现
          ┌───────────────┴───────────────────────┐
          │ 桌面: QNetworkAccessManager / AppDataLocation / qDebug │
          │ Android: Kotlin HTTP / Context.filesDir / Logcat      │
          └───────────────────────────────────────┘
```

| 层 | 职责 | 禁止 |
| --- | --- | --- |
| `core/network` | Bing 请求 URL、User-Agent、超时/重试、错误分类 | 解析 HTML、依赖具体网络库 |
| `core/parser` | HTML → 结构化数据，解析规则集中管理 | 访问网络、写数据库 |
| `core/database` | SQLite 建表/迁移/CRUD/事务，唯一执行 SQL 的地方 | 拼接 SQL、硬编码路径 |
| `core/model` | 纯数据结构，UTF-8 `std::string` | 依赖平台库 |
| `core/render` | 生成供 Web 视图加载的完整 HTML（含受控交互脚本） | 依赖 Qt WebEngine / Android WebView API |
| `core/scheduler` | 两种遗忘曲线调度算法（运行时按设置选择） | 访问网络、直接操作 UI |
| `core/quiz` | 背单词出题（4 种题型）、释义/单词选项生成、判题与判分映射 | 访问网络、直接操作 UI、写 SQL |
| `core/platform` | HttpClient、路径、日志、音频 URL 抽象接口 | 包含平台头文件 |
| `desktop/adapter` | core 数据与 Qt 类型转换，异步结果转信号槽 | 写 SQL、发网络请求、解析 HTML |
| `desktop/ui` | QWidget + QWebEngineView 展示与交互 | QML / Qt Quick、直接 SQL/网络 |
| `android/kotlin` | 原生 UI + WebView、ViewModel、协程/Flow、JNI 封装 | 写 SQL、解析 HTML、阻塞主线程 |
| `android/cpp` | jstring ↔ UTF-8 字符串转换、异步回调与线程切换 | 编写业务逻辑 |

## 3. 核心数据模型

所有字符串使用 UTF-8 `std::string`，时间统一 ISO 8601 UTC（如 `2026-11-28T10:00:00Z`）。

```cpp
struct Phonetic {
    std::string name;      // "US" / "UK"
    std::string text;      // 页面显示文本，如 "US [dʒeɪd]"
    std::string file;      // 本地缓存文件名，如 "jade_US.mp3"
    std::string url;       // 原始发音地址，本地缺失时回退必应在线播放
};

struct WordEntry {             // 由 cache.db 组装
    std::string word;
    std::string phoneticJson;    // cache.db.words.phonetic（音标 JSON）
    std::string definitionsJson; // cache.db.words.definitions（仅复习出题）
    std::string wordContent;     // cache.db.words.word_content（页面内容块 HTML）
    std::string tick;            // 最后更新日期（ISO 8601 UTC）
    std::vector<Phonetic> phonetics;
};

struct WordSummary {         // 复习列表摘要（来自 userdata.db + cache.db）
    std::string word;
    std::string note;
    std::string dueAt;
    int stage = 0;
    std::string html;   // core/render 生成的完整 HTML，复习时直接交给 Web 视图
    bool cached = false;
};

enum class ReviewGrade { Again = 0, Good = 2 };  // 仅由测试判定：错误/未通过=Again，全部正确=Good

struct ReviewState {
    std::string dueAt;
    double intervalDays = 0.0;
    int stage = 0;
    int repetition = 0;
    double stability = 1.0;   // 保持率公式中的记忆强度 S（天）
};

struct WordListItem {         // 复习页单词列表项（轻量，不含 HTML）
    std::string word;
    std::string tick;           // cache.db.words.tick，最近抓取时间
    std::string note;           // userdata.db.word_meta.note
    bool inPlan = false;        // 是否在背诵计划中（review_plan 是否有该行）
    std::string dueAt;          // 在计划中时的下次复习时间，否则为空
    int stage = 0;
};

enum class QuizType {
    WordToMeaning = 1,        // (1) 给出单词，选择释义
    AudioToWordAndMeaning = 2,// (2) 给出发音，默写单词 + 选择释义（全对才正确）
    MeaningToWordTyping = 3,  // (3) 给出第一组释义，默写单词
    MeaningToWordChoice = 4   // (4) 给出第一组释义，选择单词
};

enum class QuizLanguage { Chinese = 0, English = 1 };

struct QuizSettings {         // 存于 userdata.db.settings
    std::vector<QuizType> enabledTypes;  // 至少 1 种，默认 4 种全选
    QuizLanguage language = QuizLanguage::Chinese;
    int optionCount = 4;      // 选择题选项总数（含正确项），范围 2~6
};

enum class ReviewStrategy { Steps = 0, Retention = 1 };  // 用户可在设置页手动切换

struct AppSettings {          // 存于 userdata.db.settings
    QuizSettings quiz;
    ReviewStrategy reviewStrategy = ReviewStrategy::Steps;
};

struct QuizOption {
    std::string text;         // 释义文本或单词
    bool correct = false;
};

struct QuizQuestion {
    QuizType type;
    QuizLanguage language;
    std::string word;         // 考试单词（AudioToWordAndMeaning 不直接展示）
    std::string prompt;       // 题干：单词 / 第一组释义
    std::string audioFile;    // 本地缓存音标音频绝对路径（仅题型 2，缺失则跳过该题）
    bool requireSpelling = false;
    bool requireMeaningChoice = false;
    std::vector<QuizOption> options;  // 题型 1/2 的释义选项，或题型 4 的单词选项
};

struct QuizAnswer {
    std::string spelling;     // 默写输入（题型 2/3）
    int optionIndex = -1;     // 选择项下标（题型 1/2/4），-1 表示未选
};

struct QuizResult {
    bool correct = false;     // 题型 2 要求拼写与释义选择全部正确
    bool spellingCorrect = false;
    bool meaningCorrect = false;
    std::string correctSpelling;
    std::string correctMeaning;
    ReviewGrade grade = ReviewGrade::Again;  // 全部正确→Good，存在错误→Again
};
```

## 4. 核心接口设计（示意）

```cpp
struct HttpResult {
    int statusCode = 0;
    std::string body;
    std::string error;   // 非空表示传输层错误
};

class HttpClient {
public:
    virtual ~HttpClient() = default;
    virtual void get(const std::string& url,
                     const std::vector<std::pair<std::string, std::string>>& headers,
                     std::function<void(HttpResult)> callback) = 0;
    // 二进制下载：由平台实现写入 targetPath（目录由 core 保证存在）
    virtual void download(const std::string& url, const std::string& targetPath,
                          std::function<void(bool ok, std::string error)> callback) = 0;
};

class PlatformContext {   // 由两端实现并注入
public:
    virtual ~PlatformContext() = default;
    virtual std::string cacheDbPath() const = 0;
    virtual std::string userDataDbPath() const = 0;
    virtual std::string phoneticsDir() const = 0;      // 预留接口；音标文本已改存 cache.db
    virtual std::string audioCacheDir() const = 0;     // 音标音频缓存目录
    virtual std::string audioUrl(const std::string& file) const = 0;              // 必应在线播放地址
    virtual std::string audioPlaybackUrl(const std::string& localPath) const = 0; // WebView 可访问的本地地址
    virtual void log(LogLevel level, const std::string& message) const = 0;
    virtual HttpClient& httpClient() const = 0;
};

class WordService {
public:
    explicit WordService(const PlatformContext& context);

    // 查询/刷新：均受"同一天同一单词一次请求"限制
    void lookup(const std::string& word, bool manualRefresh,
                std::function<void(std::optional<WordEntry>, std::string error)> callback);

    std::string getNote(const std::string& word, std::string* error) const;
    void saveNote(const std::string& word, const std::string& note, std::string* error);

    // 复习页：返回 cache.db 中全部已查单词（含是否在背诵计划中）；不触发网络、不更新缓存
    std::vector<WordListItem> cachedWordList(std::string* error) const;
    // 背诵计划开关：加入时插入 review_plan（立即到期），移出时删除该行（保留注解与复习记录）
    void setRecitePlan(const std::string& word, bool inPlan, std::string* error);
    // 兼容原有到期复习入口（仅返回计划中到期单词的完整渲染结果）
    std::vector<WordSummary> reviewList(std::string* error) const;
    // 仅由背单词/测试结果提交，不提供手动评级入口：全部正确→Good，存在错误→Again
    void submitReview(const std::string& word, ReviewGrade grade, std::string* error);

    // 设置页：出题方式、释义语言与复习策略读写（userdata.db.settings）
    QuizSettings getQuizSettings(std::string* error) const;
    void saveQuizSettings(const QuizSettings& settings, std::string* error);
    ReviewStrategy getReviewStrategy(std::string* error) const;
    // 切换复习策略：在询问用户确认后调用；将全部 review_plan 按规则映射到目标策略并事务更新
    void switchReviewStrategy(ReviewStrategy target, std::string* error);
    std::string renderHtml(const WordEntry& entry) const;          // core/render
};

// core/scheduler：两种策略同时保留，运行时按 settings.review_strategy 选择；默认 Steps
class ReviewScheduler {
public:
    static ReviewState next(ReviewStrategy strategy, const ReviewState& state,
                            ReviewGrade grade, const std::string& nowUtc);
    // 计算“当前档位对应天数”，用于策略切换时的档位映射
    static double levelDays(ReviewStrategy strategy, const ReviewState& state);
    // 将源策略状态映射到目标策略：目标档位取“不超过源档位天数”的最高档
    static ReviewState convert(ReviewStrategy from, ReviewStrategy to,
                               const ReviewState& state, const std::string& nowUtc);
};

// core/quiz：纯本地出题与判分，输入来自 cache.db.words.definitions 与音标缓存
class QuizEngine {
public:
    // 按设置从背诵计划（优先到期单词）中生成一题；词库或音频不足时返回 nullopt + 原因
    std::optional<QuizQuestion> nextQuestion(const QuizSettings& settings,
                                             std::string* skipReason);
    // 判题；题型 2 仅在拼写与释义选择都正确时 correct=true
    QuizResult grade(const QuizQuestion& question, const QuizAnswer& answer) const;
};
```

桥接约定：

- 桌面：`WordAdapter : QObject` 提供 `lookup(QString, bool)`、`saveNote`、`setRecitePlan(QString, bool)`、`refreshCachedWordList`、`refreshReviewList`、`submitReview`、`getQuizSettings`、`saveQuizSettings`、`getReviewStrategy`、`switchReviewStrategy`、`nextQuizQuestion`、`gradeQuizAnswer` 槽，以及 `lookupFinished(word, html, note, inPlan, error)` / `cachedWordListReady(items)` / `reviewListReady(words, notes, htmls)` / `quizQuestionReady(question)` / `quizResultReady(result)` / `reviewStrategyChanged(strategy)` / `errorOccurred(QString)` 信号；把 `renderHtml()` 得到的 HTML 交给 `QWebEngineView::setHtml()`；查词页复选框与复习页列表的背诵开关共用 `setRecitePlan`。不提供用户手动评级（Again/Hard/Good/Easy）控件，复习计划更新仅由测试判分结果触发。
- Android：JNI 暴露少量 native 方法（`nativeCreate`、`nativeLookup`、`nativeSaveNote`、`nativeCachedWordList`、`nativeSetRecitePlan`、`nativeReviewList`、`nativeSubmitReview`、`nativeGetQuizSettings`、`nativeSaveQuizSettings`、`nativeGetReviewStrategy`、`nativeSwitchReviewStrategy`、`nativeNextQuizQuestion`、`nativeGradeQuizAnswer`、`nativeDestroy`）；结构体以合法 JSON 字符串/对象跨 JNI 传递，`renderHtml()` 由 core 在 `nativeLookup`/`nativeReviewList` 内生成后随结果返回，回调切回主线程后交给 `WebView.loadDataWithBaseURL`。多项选择题与默写题均用原生 Views/Compose 控件实现，不依赖 WebView；不提供手动评级控件，复习计划更新仅由测试判分结果触发。

## 5. 数据库与文件设计

### 5.1 文件与路径

| 文件/目录 | 用途 | 可重建 |
| --- | --- | --- |
| `cache.db` | 释义/页面内容缓存、音标 JSON、请求日期记录 | 是，可重新抓取/重建 |
| `<audioCacheDir>/<word>_US.mp3` / `<word>_UK.mp3` | 音标音频缓存（自动下载、存在即复用） | 是，可重新下载 |
| `userdata.db` | 注解及其元数据、复习计划、复习记录 | 否，不得因缓存重建丢失 |

路径由平台层注入：桌面端用 `QStandardPaths::AppDataLocation`/`CacheLocation`，Android 端用应用私有目录（`Context.filesDir`/`Context.cacheDir`），运行时创建目录。音标音频文件名固定为 `<normalizedWord>_US.mp3` / `<normalizedWord>_UK.mp3`（`normalizedWord` 为 core 规范化后的单词）。

### 5.2 `cache.db` 结构

**`words` 表**（主键 `word`）：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `word` | `TEXT PRIMARY KEY NOT NULL` | 规范化后的英文单词 |
| `phonetic` | `TEXT NOT NULL DEFAULT '{}'` | 音标 JSON，见 5.3 |
| `definitions` | `TEXT NOT NULL DEFAULT '{}'` | 释义 JSON，仅用于复习/背单词出题，见 5.4 |
| `word_content` | `TEXT NOT NULL DEFAULT ''` | 从页面提取并重写后的内容块 HTML，见 5.5 |
| `tick` | `TEXT NOT NULL` | 页面抓取/更新时间（ISO 8601 UTC） |

**`request_log` 表**（用于“同一天同一单词只请求一次”）：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `word` | `TEXT PRIMARY KEY NOT NULL` | 规范化单词 |
| `last_request_day` | `TEXT NOT NULL` | 最后一次请求 UTC 日期（`YYYY-MM-DD`） |
| `last_request_at` | `TEXT NOT NULL` | 最后一次请求时间（ISO 8601 UTC） |

未命中的单词也要写 `request_log`（请求失败同样计入一次），避免同一天重复请求。

**`version` 表**：单行单列 `version INTEGER NOT NULL`。

建表语句（版本 5）：

```sql
CREATE TABLE IF NOT EXISTS words (
    word         TEXT PRIMARY KEY NOT NULL,
    phonetic     TEXT NOT NULL DEFAULT '{}',
    definitions  TEXT NOT NULL DEFAULT '{}',
    word_content TEXT NOT NULL DEFAULT '',
    tick         TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_words_tick ON words(tick);

CREATE TABLE IF NOT EXISTS request_log (
    word             TEXT PRIMARY KEY NOT NULL,
    last_request_day TEXT NOT NULL,
    last_request_at  TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_request_log_day ON request_log(last_request_day);

CREATE TABLE IF NOT EXISTS version (version INTEGER NOT NULL);
INSERT INTO version(version) SELECT 5 WHERE NOT EXISTS (SELECT 1 FROM version);
```

> 当前不考虑旧版本兼容：实现可直接按版本 5 重建 `cache.db`（或清空 `words`/`request_log` 后重建）。`userdata.db` 不受影响。

### 5.3 `phonetic` JSON

`phonetic` 为对象，键固定为 `US` / `UK`（存在才写入）：

```json
{
  "US": {"text": "US [ðæt]", "file": "that_US.mp3", "url": "/dict/mediamp3?blob=audio%2F..."},
  "UK": {"text": "UK [ðæt]", "file": "that_UK.mp3", "url": "/dict/mediamp3?blob=audio%2F..."}
}
```

- `text`：页面显示文本；`file`：本地缓存文件名；`url`：页面提取的发音地址（本地缓存缺失时回退）。
- 音标 JSON 存储在 `cache.db.words.phonetic`，不单独写 JSON 文件。

### 5.4 `definitions` JSON（仅用于复习/背单词出题）

`definitions` 只保存出题所需的结构化释义，不用于页面展示（页面展示使用 `word_content`）。中文释义按条拆分为数组，便于选择题干扰项去重与逐条展示。

```json
{
  "AdvancedEC": [
    {"pos": "det.", "collocation": "", "ee": "used for referring to ...", "ec": ["（指较远的人或事物）那","那个"]}
  ],
  "EC": [
    {"pos": "pron.", "ec": ["(a)〔指眼前的,说过的事物或人...〕那","那个东西..."]}
  ],
  "EE": [
    {"pos": "adv.", "ee": "used when saying how much ..."}
  ],
  "WebDefinition": [
    {"pos": "", "ec": ["绝对的"]}
  ]
}
```

字段约定：

| 字段 | 说明 |
| --- | --- |
| `AdvancedEC` | 对应 Advanced E-C 区块（`#authid`） |
| `EC` | 对应 E-C 区块（`#crossid`） |
| `EE` | 对应 E-E 区块（`#homoid`） |
| `WebDefinition` | 对应 Web Definition 区块（`#webid`），**仅在英汉释义缺失时补充** |
| `pos` | 词性，来自 `.pos` / `.pos.pos1` |
| `collocation` | 固定搭配（Advanced E-C 中存在时提取），纯文本 |
| `ee` | 英英释义/英文解释，纯文本（字符串，不拆分） |
| `ec` | 英汉释义/中文解释，**字符串数组**，每条独立中文释义为一个元素 |

规则：
- 每个数组元素至少包含有意义的 `pos/ee/ec/collocation` 字段；空值可省略或置空字符串/空数组，但解析器需兼容。
- `ec` 拆分规则：同一释义行中的多个中文文本节点（如 Advanced E-C 的多个 `.bil`）、多条 `.df_cr_w` / `.p1-1` 各成为独立数组元素；单条文本中由分号（`;` / `；`）分隔的多条释义也在括号/方括号外拆分，去掉首尾空白并丢弃空项（见上方示例）。
- 所有文本由 HTML 提取后规范化为空白折叠后的纯文本（保留必要标点/省略号）。
- `WebDefinition` 不存储 `source`，只存释义文本（`ec` 数组，必要时可带 `pos`）；仅在英汉释义缺失时补充。
- **标准释义（"第一组释义"）**：按固定优先级 `AdvancedEC` → `EC` → `EE` → `WebDefinition` 取第一个非空释义组的第一个元素；中文模式取该元素的 `ec[0]`（为空则继续取该组后续元素/后续中文组），英文模式取该元素的 `ee`（为空则取 `EE` 组或后续元素的 `ee`）。`WebDefinition` 仅含中文，不参与英文模式。
- **旧缓存兼容**：旧版 `ec` 为字符串；读取时把单个字符串归一化为单元素数组，无需改动 `cache.db` 表结构或版本号；下次重新抓取时按新格式写入。

### 5.5 `word_content`（页面内容块）

`word_content` 只存储页面内容块 `div.bd_result_full contentPadding` 的 HTML（不含页面 header/footer），用于 WebView/QWebEngineView 直接展示。

**写入数据库的内容范围保持不变**（仍是内容块本身）；样式表、交互脚本与 HTML 外壳对所有单词通用，**不随单词写入数据库**，而是写死在 `core/render/dictionary_style.cpp` 中（见第 6 节），避免每个单词重复存一份几十 KB 的 CSS。

处理规则（core/parser + core/render 配合）：
- 提取范围：以 `samples/*.html` 中的 `class="bd_result_full contentPadding"` 内容为准，保留原页面结构与样式相关 class/id/交互锚点，确保 core 注入的受控 JS 能完成换页、折叠/展开、例句筛选等交互。
- 图标替换（存储时统一使用 `qrc` URL；Android 显示前替换为 `https://appassets.androidplatform.net/...`）：
  - `/rp/sELsmGMx14tjWB0Mgm6l_mYUXlk.png`（tag 右侧箭头） -> `qrc:///wordhelper/arrow.png`
  - `/rp/AtARG30j112F-dQHQsDT2Z12JkI.png`（词性右侧箭头） -> `qrc:///wordhelper/arrow_border.png`
  - `/rp/UcDv6OGKscUZY3PngG0O-W7gfbo.png`（音标附近/句子筛选图标雪碧图） -> `qrc:///wordhelper/phonetic.png`
  - `/rp/3sti29Lev-2zsaRcJkEL_QbLxuU.png`（翻页箭头雪碧图） -> `qrc:///wordhelper/page_arrow.png`
  - `/rp/149ELCD0afGlDErN4pJ-jY7Sekg.png`（网络释义小圆点） -> `qrc:///wordhelper/bullet.png`
- CSS：**不写入数据库**。解析器不再抽取原页面 `<style>`；样式表由 `core/render/dictionary_style.cpp` 内置提供，图标地址已预先改写为应用内资源地址。
- 音标发音：词头音标相关音频链接改为可加载本地缓存的形式。缓存中记录原始 `url` 与本地 `file`；渲染时优先使用本地音频播放地址，缺失时可回退到 Bing `https://cn.bing.com` + 原始 `data-mp3link`。
- Sample Sentence：删除音频/视频图标与 `audio/video/source` 等媒体标签/控件；例句音视频不缓存。
- 例句筛选控件：Sample Sentence 区的"例句筛选"整块丢弃，不进入数据库也不进入渲染结果——
  - `div#filter.filter`（筛选面板，含 `Definition` / `Category` / `Source` / `Difficulty` 四组筛选项）；
  - `div#filshow`（"More sentence filters" 展开按钮）与 `div#filhide`（"Hide sentence filters" 收起按钮）。
  - 例句列表本身（`#sentenceSeg`）与 `Show examples` 开关（`#ex_id`）保留。
- 链接重写：
  - 单词查询链接（如 `/dict/search?q=...`、`https://cn.bing.com/dict/search?q=...`）重写为 `wordhelper://lookup?word=<urlencoded>`，由应用内部拦截并发起查词。
  - 其它外部跳转链接移除跳转（保留文本）或改为无导航占位，禁止打开外部网页。
- 清理范围：移除 header/footer、原页面 `<script>` 与内联事件、外部图片/媒体引用；保留内容展示与交互必需的结构和属性，交互脚本由 `core/render` 注入受控实现。
- 兼容旧缓存：旧版本曾把页面 `<style>` 一并写入 `word_content`，渲染层会剔除历史遗留的 `<style>` 块再拼装内置样式表，因此无需升级 `cache.db` 版本即可继续复用旧缓存。
- 兼容旧缓存（例句筛选）：旧版本曾把 `#filter` / `#filshow` / `#filhide` 控件写入 `word_content`，渲染层会按 `<div>` 嵌套层级整块剔除这些历史遗留控件，因此旧缓存单词无需等到下一次抓取即可看到干净的样例区。

### 5.6 `userdata.db` 结构（定稿）

不记录收藏、查询次数、查询时间；只有用户写注解时才创建/更新 `word_meta` 行（注解清空时删除该行）。`review_plan` 即"背诵计划"成员表：有行表示加入背诵，无行表示不背诵。

| 表 | 字段 | 说明 |
| --- | --- | --- |
| `word_meta` | `word TEXT PRIMARY KEY` | 有注解的单词 |
| | `note TEXT NOT NULL` | 个人注解 |
| | `note_updated_at TEXT NOT NULL` | 注解更新时间（ISO 8601 UTC） |
| | `created_at TEXT NOT NULL` | 首次记录注解时间 |
| `review_plan` | `word TEXT PRIMARY KEY` | 复习计划 |
| | `due_at TEXT NOT NULL` | 下次复习时间 |
| | `interval_days REAL NOT NULL DEFAULT 0` | 当前复习间隔（天） |
| | `stage INTEGER NOT NULL DEFAULT 0` | 固定阶梯策略的档位索引 |
| | `repetition INTEGER NOT NULL DEFAULT 0` | 连续正确次数 |
| | `stability REAL NOT NULL DEFAULT 1.0` | 保持率策略的记忆强度 S（天） |
| | `updated_at TEXT NOT NULL` | 计划更新时间 |
| `review_records` | `id INTEGER PRIMARY KEY AUTOINCREMENT` | 复习记录 ID |
| | `word TEXT NOT NULL` | 单词 |
| | `reviewed_at TEXT NOT NULL` | 复习时间（ISO 8601 UTC） |
| | `grade INTEGER NOT NULL` | 测试判定结果（0=Again 未通过，2=Good 通过）；不提供手动评级 |
| `settings` | `key TEXT PRIMARY KEY NOT NULL` | 设置项键名，如 `quiz_types`、`quiz_language`、`quiz_option_count`、`review_strategy` |
| | `value TEXT NOT NULL` | 设置项值（`quiz_types` 存逗号分隔的题型编号，其余存枚举名/整数；`review_strategy` 存 `Steps`/`Retention`） |
| `version` | `version INTEGER NOT NULL` | 数据库版本号（单行单列，当前目标版本 3） |

跨库逻辑关联：`word_meta` / `review_plan` 中的单词应存在于 `cache.db.words`；跨库无物理外键，由业务层保证。`cache.db` 重建后用户数据（含背诵计划、注解、出题设置、复习策略）按单词/键值保留，不丢失。

`settings` 默认值（首次读取时写入）：`quiz_types = "1,2,3,4"`、`quiz_language = "Chinese"`、`quiz_option_count = 4`、`review_strategy = "Steps"`。

### 5.7 迁移策略

1. 打开数据库读取 `version` 表当前版本；低于目标版本时执行升级。
2. `cache.db` 当前不考虑兼容：可直接清空/重建可恢复表（`words`、`request_log`）或重建整个库。
3. `userdata.db` 仍需保持迁移安全（只增不删、事务执行、失败回滚）；不得删除注解、复习计划、复习记录或出题设置。v1 → v2 幂等迁移：`CREATE TABLE IF NOT EXISTS settings (...)` 并写入默认设置；已存在的 `word_meta`、`review_plan`、`review_records` 数据原样保留。v2 → v3 幂等迁移：补齐 `review_strategy` 设置（不存在时写入 `Steps`），不改动 `review_plan` 已有字段与记录。
4. 两个库各自独立管理版本。
5. 所有 SQL 使用占位符绑定参数。

## 6. HTML 渲染与显示

core/render 生成完整 HTML 文档：主体内容来自 `cache.db.words.word_content`（已提取/重写的内容块），必要时补充页面展示所需的包装结构与样式。

**写死在 core 中、不写入数据库的静态资源**（`src/core/src/render/dictionary_style.cpp`）：

| 内容 | 说明 |
| --- | --- |
| 必应词典样式表 | 取自必应词典页面头部 `<style>` 中与内容块相关的规则（页面样例见 `samples/*.html`），图标地址已改写为应用内资源；对外接口 `dictionaryStyleCss()` |
| 受控交互脚本 | 换页、释义切换、折叠/展开、音标播放；对外接口 `dictionaryInteractionScript()`（例句筛选控件已丢弃，不再处理筛选交互） |
| HTML 外壳 | `<!DOCTYPE html>`、`<head>` 元信息与 `<body><div class="contentPadding lwwb-wrap">` 包装结构 |

这样两端渲染结果完全一致，且 `cache.db` 中每个单词只保存内容块本身（不再重复保存几十 KB CSS）。

安全与行为约束（core 内统一处理）：
- `parser` 按白名单序列化 `div.bd_result_full contentPadding` 内容块：保留展示/交互必需的标签与 `id/class/data-*/style` 等属性，移除 `<script>`、表单控件、内联 `on*` 事件与 `style` 中的 `url(...)`/`expression(...)`；样式表与受控交互脚本由渲染层统一注入。
- 禁止 `javascript:`/`vbscript:` 等危险 URL；`javascript:void(0)` 改写为 `href="#"` 后由受控脚本接管。
- 仅允许 `wordhelper://lookup?word=<urlencoded>` 内部查词链接；其它外部链接改写为 `href="#" data-lwwb-external="1"`，不得直接导航。
- 图标统一替换为应用内资源（桌面 `qrc:///wordhelper/...`；Android 替换为 `https://appassets.androidplatform.net/wordhelper/...`），样式中的背景图标 `url(...)` 同步重写；不加载远程图片资源。
- 内置样式表中的图标地址必须是合法的 `url(...)` 写法（早期实现写成了裸地址 `background-image:qrc:///...`，浏览器会直接丢弃该声明，导致发音喇叭、折叠箭头、翻页箭头等图标全部缺失）。雪碧图必须使用必应原始图片：CSS 依赖 `background-position` 取图，裁剪过的图片会取不到图标。
- 仅保留词头 US/UK 音标按钮的音频地址（`data-lwwb-audio` 优先本地缓存文件，缺失时回退受控必应 `/dict/mediamp3`）；例句音视频及播放控件不保留。

端侧设置：
- **页面基址（必须显式设置）**：`setHtml`/`loadDataWithBaseURL` 不带基址时，页面会以 `data:` URL 加载，属于**不透明源**；此时浏览器会拦截 `qrc:` 图标与 `file://` 本地音频（图片不显示、发音无法播放）。基址还会决定"本地内容可否访问远程资源"：
  - 不透明源（`data:`）：`qrc`/`file` 被拦截，远程 `https` 可用。
  - `file:` 源（本地内容）：`qrc`/`file` 可用，远程 `https` 被拦截（除非放开 `LocalContentCanAccessRemoteUrls`）。
  - 应用自有源（桌面 `qrc:///wordhelper/`、Android `https://appassets.androidplatform.net/`）：`qrc`/`file`/远程 `https` 全部可用，且无需放开任何额外权限。
  - 因此两端统一采用"应用自有源"作为基址。
- 桌面：`QWebEngineView::setHtml(html, QUrl("qrc:///wordhelper/"))`；`JavascriptEnabled=true`（用于换页/折叠/展开/播放控制），`LocalContentCanAccessFileUrls=true`，`AutoLoadImages=true`（仅用于本地资源图标）；`QWebEngineUrlRequestInterceptor` 限制子资源仅加载 `qrc/data/blob/about`、应用私有目录下的本地音频与受控必应音标音频；`acceptNavigationRequest` 仅放行 `wordhelper:` 与受控本地资源。
- Android：`WebView.settings.javaScriptEnabled = true`、`allowFileAccess = true`（仅应用私有目录）；页面基址取 `https://appassets.androidplatform.net/`（见 `UiFormat.PAGE_BASE_URL`）；通过 `shouldInterceptRequest` 将 `https://appassets.androidplatform.net/wordhelper/` 映射到应用 `assets/wordhelper/` 图标、把 `https://appassets.androidplatform.net/audio/<file>` 映射到应用私有目录 `audio/<file>`（本地音标音频与页面同源，避免 `file://` 子资源被拦截）；`shouldOverrideUrlLoading` 拦截 `wordhelper://lookup?word=...` 并调用应用内查词，其它外部链接拦截；`shouldInterceptRequest` 阻断远程图片与非受控资源。
- Android 渲染前将 `qrc:///wordhelper/` 替换为 `https://appassets.androidplatform.net/wordhelper/`；Android 端 `audioPlaybackUrl()` 返回 `https://appassets.androidplatform.net/audio/<file>`（与页面同源），桌面端仍返回 `file://` 本地路径。

## 7. 缓存策略

- **每日一次请求**：规范化单词后查 `request_log`；`last_request_day == 今天 UTC 日期` 时不再发请求，只读本地缓存。无缓存且今日已请求时返回提示"今日已查询过该词，本地无缓存"。
- **请求即记账**：发起请求前写入/更新 `request_log`，无论成功失败都计入当日次数；跨天自动允许再次请求。
- **手动查询/刷新**：与首次查询共用同一判断；按钮可触发查询，但仍受每日一次限制，不得绕过。
- **复习与背单词不更新缓存**：`cachedWordList()`、`reviewList()`、`setRecitePlan()`、设置读写与背单词出题/判分流程只读 `cache.db` + 本地音频缓存（及 `userdata.db`），不发网络请求、不写 `cache.db`。
- **页面资源缓存**：远程图片不缓存；页面图标改为应用资源；音标音频自动缓存；例句音频与视频不缓存且不在页面中保留。
- **音标文本缓存**：音标 JSON 存入 `cache.db.words.phonetic`；不单独写音标 JSON 文件。

## 8. 关键数据流

### 8.1 查询 / 手动刷新

1. UI 输入单词 → `WordService::lookup(word, manualRefresh, callback)`。
2. core 规范化单词，检查 `request_log`：
   - 今日已请求：读取 `cache.db`，命中则返回；未命中返回提示，不发请求。
   - 今日未请求：写 `request_log`，通过注入的 `HttpClient` 请求 `https://www.bing.com/dict/search?q=<urlencoded word>`。
3. HTTP 非 2xx / 传输失败 / 解析失败：返回明确错误；本地有缓存时同时返回并提示"离线缓存"。无可用词条时由 `renderErrorHtml(word, detail)` 生成应用内失败页，主文案为"查询<word>失败，请确保拼写正确。"，以清晰的中英文字体栈与居中卡片样式展示简要失败原因，不加载远程资源，也不同步到复习页。
4. 成功：`parser` 提取音标 JSON、`definitions`（出题用）和 `word_content`（页面内容块）→ 重写图片/链接/音频引用 → 异步下载缺失音标音频 → 事务写 `words`（`ON CONFLICT(word) DO UPDATE`）→ 回调 `WordEntry`。
5. adapter/Kotlin 调用 `renderHtml()`（失败时调用 `renderErrorHtml()`），把 HTML 交给 `QWebEngineView` / `WebView` 显示；WebView 拦截 `wordhelper://lookup?word=...` 回调应用内查询。
6. 查词页返回/展示当前单词的"添加到背诵计划"复选框状态（来自 `review_plan` 是否有该单词）；用户勾选或取消时调用 `setRecitePlan(word, true/false)`：
   - 勾选：在 `userdata.db.review_plan` 插入初始行（`due_at = nowUtc`，`stage/interval_days/repetition = 0`，`stability = 1.0`），遗忘曲线从新词开始；
   - 取消：删除 `review_plan` 中该行，不删除 `word_meta.note` 与 `review_records`；
   - 同一个单词的复选框状态在查词页与复习页之间实时同步；查词失败或未命中缓存时复选框置灰，不允许加入不存在的单词。

### 8.2 复习页（原"背单词"页）：全部已查单词与个人注解

1. `cachedWordList()`：左连接 `cache.db.words` 与 `userdata.db.word_meta`、`userdata.db.review_plan`，返回**全部已查过的单词**（按 `tick` 倒序），每项含 `word`、`tick`、`note`、`inPlan`、`dueAt`、`stage`；不触发网络、不更新缓存。列表项不携带 `word_content`/HTML，用户选中某个单词时再按需调用 `renderHtml()` 展示词典页面。
2. 每行提供"是否背诵"复选框，与查词页复选框共用 `setRecitePlan(word, inPlan)`；可查看/编辑个人注解（`saveNote`），注解为空时删除 `word_meta` 行。
3. 复习页保留到期复习入口：`reviewList()` 仍返回 `review_plan` 中 `due_at <= now` 的单词，供查看到期情况；但**不提供用户手动评级**（不出现 Again/Hard/Good/Easy 按钮）。复习计划的更新时间由背单词页的测试判分结果驱动：`submitReview(word, grade)` → `ReviewScheduler::next()` 计算下一次时间 → 更新 `review_plan` → 插入 `review_records`。
4. 复习页与背单词页的关系：复习页管理"查过哪些词、是否背诵、注解与复习计划/记录"，背单词页负责按计划实际出题并据此更新遗忘曲线状态。

### 8.3 背单词页（试题方式）

1. 出题范围：`review_plan` 中 `inPlan` 的单词，优先取 `due_at <= now` 的到期单词；到期单词不足时按 `tick` 倒序从计划内补足，避免可练习题不够。未加入背诵计划的单词不出题。
2. 出题方式由 `QuizSettings.enabledTypes` 控制，设置中可启用 1~4 种题型；`QuizEngine::nextQuestion()` 从启用题型中随机选择一种，并检查当前单词是否具备该题型的必要条件（中文释义/英文释义/本地音标音频），不满足则换一题或跳过该单词并返回跳过原因，不发起网络请求、不更新缓存。题型 2 在显示新题后由桌面端内置播放器自动播放本地缓存音频（不调用外部播放器）：Windows 使用 MCI（winmm），Linux 优先使用 Qt Multimedia（缺失时回退内置 WebEngine `<audio>`），其它 PC 系统使用内置 WebEngine `<audio>`；用户也可点击“播放发音”重播。
3. 四种题型的题干与判分规则：

   | 题型 | 题干 | 作答 | 判分 |
   | --- | --- | --- | --- |
   | (1) `WordToMeaning` | 单词（可附音标） | 从选项中选择释义 | 选中项等于标准释义即正确 |
   | (2) `AudioToWordAndMeaning` | 播放音标发音（不显示单词） | 默写单词 + 从选项中选择释义 | **拼写与释义选择全部正确才判为正确**；两部分分别给出对错反馈 |
   | (3) `MeaningToWordTyping` | 第一组释义（中/英按设置） | 默写单词 | 拼写正确即正确 |
   | (4) `MeaningToWordChoice` | 第一组释义（中/英按设置） | 从选项中选择单词 | 选中项等于考试单词即正确 |

4. 释义语言：`QuizSettings.language` 为 `Chinese` 或 `English`，统一决定题型 (1)(2) 的释义选项与题型 (3)(4) 的释义题干。中文模式取 `ec` 数组中的标准释义，英文模式取 `ee`；英文模式下缺少 `ee` 的单词不出题。
5. 干扰项生成（核心约束）：
   - 释义选项（题型 1/2）与单词选项（题型 4）的备选答案均从 `cache.db.words` 单词库中随机选取其他单词生成。
   - **释义干扰项不得与考试单词的释义重复**：候选释义与考试词 `definitions` 中全部 `ec` 数组元素和 `ee` 文本逐一做规范化比较（忽略大小写、首尾空白与多余空格），相同者一律排除；干扰项彼此之间也不得重复。单词选择题的干扰项单词不得等于考试单词，且其释义同样不得与考试词释义重复，避免产生歧义。
   - 选项数量由 `QuizSettings.optionCount` 决定（含正确项，默认 4，范围 2~6）；随机打乱选项顺序，正确项位置不固定。若候选不足，按可用数量减少选项（最少 1 个正确 + 1 个干扰）；若连一个合规干扰项都没有，则跳过该词/该题并提示"词库释义不足，无法生成选择题"。
6. 判分与调度联动：每答完一题调用 `QuizEngine::grade()`；**全部正确判为通过（`ReviewGrade::Good(2)`），存在任一错误判为不通过（`ReviewGrade::Again(0)`）**，再通过 `submitReview(word, grade)` 更新 `review_plan` 与 `review_records`。不提供手动评级，是否记住仅由测试结果确定。默写拼写比较忽略首尾空白与大小写，其余字符须完全一致。
7. 错题重测与测试结束：程序启动时不自动开始测试，需用户手动点击“开始复习”后才开始本轮复习；一轮复习仅抽取当天到期（`due_at <= nowUtc`）的背诵计划单词，在开始时一次性生成全部首轮试题，并通过 core 日志抽象（桌面端为 `qInfo`/`qDebug`，测试端为 `stdout`）输出题型、语言、单词、题干、正确选项标记与音频路径，便于人工核对；首轮答错的单词进入重测队列，在首轮结束后各重测一次（重测题生成时同样输出），不无限重测。首次作答即全部正确的单词立即以 `Good` 提交复习结果；答错单词待重测结束后统一以 `Again` 提交（存在错误即不通过），每词只提交一次复习结果。首轮与重测都完成后进入完成状态，提示“已完成今天的复习”，不再无限出“下一题”；当天无到期单词时点击“开始复习”也直接提示“已完成今天的复习”。
8. 桌面交互约束：“提交答案”与“下一题”不同时显示；每题只允许提交一次，提交后锁定作答区；回答正确时立即自动进入下一题，回答错误时显示“下一题”由用户手动继续；未开始时显示“开始复习”，全部完成后显示“已完成今天的复习”并保留“开始复习”按钮供再次检查。

### 8.4 设置页

1. 展示并修改 `QuizSettings`：4 种出题方式的启用状态（至少保留 1 种）、释义语言（中文/英文）、每题选项数量（默认 4）。保存时通过 `saveQuizSettings()` 事务写入 `userdata.db.settings`；下次进入背单词页立即生效，不触发网络、不修改 `cache.db`。
2. 复习策略切换：设置页提供 `STEPS` / `RETENTION` 单选。用户选择不同策略后，先弹出确认框，明确说明“将按当前档位天数映射到新策略中不超过当前档位天数的最高档，可能改变后续复习间隔与到期时间”；用户取消则不做任何修改。
3. 确认后调用 `switchReviewStrategy(target)`：在一个事务中读取全部 `review_plan` 行，按下述规则计算新 `ReviewState` 并逐行更新，同时把 `settings.review_strategy` 更新为目标策略；任一行失败整体回滚。`review_records`、`word_meta` 不变。
4. 档位映射规则（按“当前档位天数”对齐，不放大）：
   - STEPS 档位天数固定为 `[1/72, 1, 2, 4, 7, 15, 30]`（对应 20 分钟、1/2/4/7/15/30 天）。
   - RETENTION 的当前档位天数取 `intervalDays`（若 `intervalDays <= 0` 则按 `-stability * ln(0.9)` 计算）。
   - `STEPS -> RETENTION`：`targetDays = stepsDays[clamp(stage)]`；`stability = max(S_min, targetDays / (-ln(0.9)))`；`intervalDays = targetDays`；`stage` 设为 STEPS 中不超过 `targetDays` 的最高档索引（保持一致）；`dueAt = updatedAt + intervalDays`。
   - `RETENTION -> STEPS`：`sourceDays = intervalDays`；选取 `stepsDays` 中 `<= sourceDays` 的最高档作为新 `stage`（若 `sourceDays < 1/72` 则取第 0 档）；`intervalDays = stepsDays[stage]`；`stability = max(S_min, intervalDays / (-ln(0.9)))`；`dueAt = updatedAt + intervalDays`。
   - 切换不改变 `repetition`，不写入 `review_records`（不是一次复习）；仅重算计划字段，使后续 `next()` 按目标策略继续推进。

## 9. 遗忘曲线的双策略（运行时可切换）

两种算法都保留在代码中，接口相同，**允许用户在设置页手动切换**；当前策略存入 `userdata.db.settings.review_strategy`（默认 `Steps`），`WordService` 按该设置选择调度实现。构建不再依赖 `EBBINGHAUS_STRATEGY` 编译宏选择单一策略（若保留宏，仅作为默认值来源，不阻止运行时切换）。

| 策略 | 算法 | 字段使用 |
| --- | --- | --- |
| `STEPS`（默认） | 固定阶梯：20 分钟 / 1 天 / 2 天 / 4 天 / 7 天 / 15 天 / 30 天；`Good`（测试通过）前进一档，`Again`（测试不通过）回到第一档 | `stage`、`interval_days`、`due_at` |
| `RETENTION` | 保持率公式 `R = e^(-t/S)`，目标 `R = 0.9`，`t = -S·ln(0.9)`；`Good`（测试通过）增大 `S`，`Again`（测试不通过）减小 `S`（设上下限） | `stability`、`interval_days`、`due_at` |

切换规则（用户确认后执行）：
- 以“当前档位对应天数”作为对齐基准：STEPS 取当前 `stage` 对应天数；RETENTION 取 `intervalDays`（异常时回退 `-stability*ln(0.9)`）。
- 目标策略取**不超过该天数的最高档**（不放大间隔）；映射后同步更新 `stage/interval_days/stability/due_at`，保持 `repetition` 不变，不插入 `review_records`。
- 具体公式与事务要求见 8.4；映射完成后后续复习统一按新策略的 `next()` 计算。

`repetition` 与 `review_records` 两种策略都维护，便于统计分析。不提供用户手动评级：测试判定结果二元映射为 `Good`（通过，全部正确）/ `Again`（不通过，存在错误）并写入同一套调度；`Hard`/`Easy` 不作为用户输入。

## 10. 依赖关系与选型

已确认**不需要 JS 引擎抓取数据**：`samples/jade_har.json` 中唯一的词典数据响应是 `dict/search` 的初始 HTML，其余请求均为脚本、遥测、登录/奖励或自动补全；音标、释义、例句（含隐藏标签页与例句区）都在该 HTML 中。以下为最终依赖清单，版本在 `third_party/<库>/VERSION` 中锁定并附 `LICENSE`，禁止使用无 tag 的分支 HEAD。

### 10.1 依赖总览

| 依赖 | 用途 | 许可证 | 桌面接入 | Android NDK 接入 | 进入 core |
| --- | --- | --- | --- | --- | --- |
| C++17 标准库 | 字符串、容器、文件读写 | 语言标准 | 编译器（C++17） | NDK r25+（Clang，C++17） | 是 |
| SQLite amalgamation（`sqlite3.c/.h`） | `cache.db` / `userdata.db` 唯一 SQL 入口 | Public Domain | vendored 静态库 | vendored 静态库 | 是 |
| Gumbo Parser | 容错 HTML5 解析（必应页面含大量脚本与不规范嵌套） | Apache-2.0 | vendored 静态 C 库 | vendored 静态 C 库 | 是 |
| nlohmann/json | 释义 JSON、音标 JSON、JNI 结构体序列化 | MIT | 单头文件 include | 单头文件 include | 是 |
| GoogleTest | core 单元测试 | BSD-3-Clause | `third_party/googletest` vendored，仅测试 target | 不接入 | 否（仅测试） |
| Qt 6 Core / Widgets / Network / WebEngineWidgets | 桌面 UI、注入 HTTP、HTML 显示 | LGPL-3.0 / GPL-3.0 / 商业（以所用版本授权为准） | `find_package(Qt6 ...)` | 不使用 | 否 |
| Qt 6 Test | 桌面适配层/UI 测试 | 同上 | `find_package(Qt6 COMPONENTS Test)` | 不使用 | 否 |
| Kotlin stdlib + kotlinx-coroutines + lifecycle-viewmodel-ktx + AppCompat | Android UI 与异步调用 | Apache-2.0 | 不使用 | Gradle 依赖 | 否 |
| Android SDK：`WebView`、`HttpURLConnection`、`org.json` | HTML 显示、注入 HTTP、JNI JSON 解析 | Android SDK License | 不使用 | 平台内置，无需第三方库 | 否 |
| JUnit4 + kotlinx-coroutines-test | Android 单元测试 | EPL-1.0（**与 GPL 不兼容**，仅测试期使用、不随应用分发）/ Apache-2.0 | 不使用 | `testImplementation`（仅测试） | 否 |

### 10.2 依赖图

```text
core (C++17)
├── sqlite3 amalgamation  ── database/
├── Gumbo Parser          ── parser/
├── nlohmann/json         ── database/ render/ JNI 数据封装
└── platform 抽象接口      ── 无第三方实现依赖（由两端注入）

desktop app
├── core（直接链接）
├── Qt6 Core / Widgets / Network / WebEngineWidgets
└── Qt6 Test（仅测试）

android app
├── core（NDK 编译为 .so，JNI 调用）
├── Android SDK: WebView / HttpURLConnection / org.json
├── Kotlin coroutines / lifecycle-viewmodel / AppCompat
└── JUnit4 / coroutines-test（仅测试）

测试专用：GoogleTest（仅桌面 core 测试），不进入运行时、不进入 NDK
```

### 10.3 接入约定

- 第三方源码统一放在 `third_party/`：每个库一个目录，含 `VERSION`、`LICENSE`、源码与构建片段。桌面 CMake 与 `app/src/main/cpp/CMakeLists.txt` 都从同一份源码构建，保证双端版本一致、离线可构建。
- 桌面：`third_party/CMakeLists.txt` 用 `add_library(sqlite3 STATIC ...)`、`add_library(gumbo STATIC ...)` 与 INTERFACE 目标 `json`；`find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network WebEngineWidgets Test)` 仅用于桌面目标。GoogleTest 从 `third_party/googletest` 固定 tag vendored，通过 `add_subdirectory(... EXCLUDE_FROM_ALL)` 只链接测试目标，离线可构建。
- Android：NDK CMake 同样把 sqlite3/gumbo 编成静态库并链接进 JNI `.so`；**不引入 Qt、不引入 GoogleTest**。HTTP 使用平台 `HttpURLConnection` 经 JNI 注入，不引入 OkHttp；如后续确需替换，必须更新本表（许可证、版本、两端接入方式）。
- 音标音频缓存不需要新的第三方库：core 用标准库文件 API 管理 `<word>_<name>.mp3`，下载通过 `HttpClient::download()` 由平台实现写入目标文件；下载失败可重试，不影响词典文本缓存。
- `QWebEngineView` 内含 Chromium/JS 运行时，仅用于按约定显示 HTML、执行 core 注入的受控交互脚本（换页/折叠/展开/音标播放）以及非 Windows 平台的内置 `<audio>` 音频播放，不参与数据抓取、不请求远端页面数据。分发前需按所用 Qt 版本核对 LGPL/GPL/商业授权及 Chromium 附带的第三方许可证。
- Linux 桌面音频播放优先使用 Qt6 Multimedia 模块（`find_package(Qt6 QUIET COMPONENTS Multimedia)`，与其余 Qt6 模块同许可证；缺失时自动回退内置 WebEngine `<audio>`），不新增第三方库；Android 端不使用 Qt。
- 本机工具链路径与实测版本见第 10.6 节；创建工程后需按该节处理环境缺口，再执行两端构建验证。

### 10.4 GPLv3 兼容性结论

项目整体采用 **GPLv3**。依据 FSF 的许可证兼容性列表：

| 依赖 | 与 GPLv3 的关系 | 结论 |
| --- | --- | --- |
| C++17 标准库（libstdc++ 带运行时例外 / libc++ Apache-2.0） | 兼容 | 无冲突 |
| SQLite（Public Domain） | 兼容 | 无冲突，保留版权声明即可 |
| Gumbo Parser（Apache-2.0） | Apache-2.0 与 GPLv3 兼容（但与 GPLv2 不兼容） | 无冲突；须随分发附 Apache-2.0 全文与 NOTICE |
| nlohmann/json（MIT/Expat 类） | 兼容 | 无冲突；须保留版权与许可声明 |
| GoogleTest（BSD-3-Clause） | 兼容 | 无冲突；仅测试期使用 |
| Qt 6（GPLv3 或 LGPLv3） | 两者都与 GPLv3 兼容；WebEngine 模块同样提供 GPLv3 授权 | **无冲突**。推荐直接用 Qt 的 GPLv3 构建，使整个应用授权一致；若用 LGPLv3 构建，需额外履行 LGPL 的库替换/通知义务 |
| Qt WebEngine 内嵌 Chromium 及第三方组件 | 主要为 BSD/Apache/MIT 类等 GPLv3 兼容许可证 | 无冲突；分发时须附带 Qt 提供的第三方许可证清单与声明文件 |
| Kotlin / 协程 / ViewModel / AppCompat（Apache-2.0） | 兼容 | 无冲突 |
| Android SDK / `WebView` / `HttpURLConnection` / `org.json` | 开发 SDK 与平台 API，不是需并入应用的依赖 | 无冲突；不分发 SDK 组件本身 |
| JUnit4（EPL-1.0） | **与 GPL 不兼容**（FSF 明确列出） | **需特殊处理**：只作为构建/测试工具，`testImplementation` 引入，不进入发布的 APK/安装包，也不把其代码并入 GPLv3 产物；测试源码与生产源码分离并在仓库中保留其原始许可证。若未来要求源码树完全 GPLv3 兼容，需替换测试运行器（如改用 Apache-2.0 授权的测试框架/自建 runner） |

**总体结论**：除 JUnit4 的 EPL-1.0 需要"仅测试期使用、不随产物分发"的隔离外，**现有依赖与 GPLv3 没有许可证冲突**。Apache-2.0（Gumbo、Kotlin/AndroidX、Chromium 组件）与 GPLv3 兼容，但**不能误选 GPLv2**；项目许可证应明确写作 `GPL-3.0-only` 或 `GPL-3.0-or-later`，不要混用 GPLv2。

**GPLv3 分发义务提醒**（不属于依赖冲突，但必须履行）：随二进制分发提供完整对应源码、保留各依赖许可证/NOTICE、提供安装信息（若适用）；若通过 Google Play 分发，还需遵守其开发者协议（与 GPLv3 本身不冲突）。必应词典数据的抓取与使用涉及服务条款/版权风险，与许可证兼容性无关，需另行评估，且本地缓存不应随应用再分发。

### 10.5 版本锁定建议

以下为实现时应写入各依赖 `VERSION` 文件或构建脚本的锁定目标；如因平台限制调整，必须同时更新本表与两端构建配置。禁止使用无 tag / 浮动版本。

| 依赖 | 锁定版本或版本约束 | 备注 |
| --- | --- | --- |
| CMake | ≥ 3.22 | 桌面与 Android NDK CMake 使用同一最低版本 |
| C++ 编译器 | C++17 | 桌面 GCC/Clang/MSVC；Android NDK Clang |
| Qt | Qt 6.x LTS（≥ 6.5，必须含 `QtWebEngineWidgets`、其依赖模块 `WebChannel`/`Positioning`/`TaskTree` 与 `QtTest`） | 当前锁定 `6.12.1`（`msvc2022_64`，WebEngine 现为独立的 Qt Extension Module），见 `CMakePresets.json` 与 10.6 节；按 GPLv3 授权安装 |
| SQLite amalgamation | 3.54.1（`sqlite-amalgamation-3540100.zip`） | 官方 amalgamation，头文件放 `third_party/sqlite/include/` 避免 `VERSION` 遮蔽标准 `<version>`，连同 `LICENSE` 放入 `third_party/sqlite/` |
| Gumbo Parser | 0.10.1 | C 源码，`third_party/gumbo/` |
| nlohmann/json | 3.11.x 单头文件 | `third_party/json/include/nlohmann/json.hpp` |
| GoogleTest | 1.14.0 | 仅桌面测试，`third_party/googletest` vendored 固定 tag，不进入运行时 |
| Android Gradle Plugin | 8.x | 与 Gradle 版本配套 |
| Gradle | 8.x | 使用 Gradle Wrapper，提交 `gradle-wrapper.properties` |
| JDK | 17 | AGP 8.x 要求 |
| Android NDK | r25+（建议 r26 LTS） | 提供 `std::filesystem` 与 C++17 支持 |
| Android `minSdk` | 24 | 由 Kotlin WebView 与音频播放需求确定，可在实现时上调 |
| Kotlin | 与 Kotlin Gradle 插件同版本（1.9+/2.x） | stdlib 与插件版本保持一致 |
| kotlinx-coroutines | 1.8.x | core/android |
| androidx.lifecycle | 2.8.x | `lifecycle-viewmodel-ktx` |
| androidx.appcompat | 1.7.x | 传统 View UI 使用；若改用 Compose 需替换并更新本表 |
| JUnit4 | 4.13.2 | 仅测试，EPL-1.0；不随应用分发 |
| kotlinx-coroutines-test | 1.8.x | 仅测试，与 coroutines 版本一致 |

`third_party/` 目录结构示例：

```text
third_party/
├── sqlite/
│   ├── VERSION          # 例：3.45.3
│   ├── LICENSE          # Public Domain 声明
│   └── sqlite3.c/.h
├── gumbo/
│   ├── VERSION          # 例：0.10.1
│   ├── LICENSE          # Apache-2.0
│   └── src/
├── json/
│   ├── VERSION          # 例：3.11.3
│   ├── LICENSE          # MIT
│   └── include/nlohmann/json.hpp
└── README.md            # 依赖来源 URL、许可证、更新说明
```

实际目录内容：`sqlite/` 下为 `sqlite3.c` 与 `include/sqlite3.h`、`include/sqlite3ext.h`；`json/` 下为 `include/nlohmann/json.hpp`；`googletest/` 下为 `googletest/`、`googlemock/` 与根 `CMakeLists.txt`。

### 10.6 本机工具链现状（2026-12-05 检查）

| 工具 / 组件 | 路径 | 实测版本 | 状态 |
| --- | --- | --- | --- |
| CMake（Qt 自带） | `D:\Qt\Tools\CMake_64\bin\cmake.exe` | 3.30.5 | 可用，满足 ≥ 3.22 |
| Qt 6（桌面目标） | `D:\Qt\6.12.1\msvc2022_64` | 6.12.1 | **桌面端已可用**：Qt 6.12 起 WebEngine 作为独立扩展模块（Extension Module）通过 Maintenance Tool 安装到该套件，另补装 `qtwebchannel`、`qtpositioning`、`qttasktree` 依赖；配 MSVC 2022 BuildTools 已构建并通过桌面程序启动冒烟测试 |
| Qt 6（其它套件） | `D:\Qt\6.11.1\mingw_64`、`D:\Qt\6.12.1\mingw_64`、`D:\Qt\6.12.0\msvc2022_64` | — | 均**缺少 `QtWebEngineWidgets`**（6.12.0 的 WebEngine 在扩展模块更新后已被移除），不作为桌面目标；如需切换套件必须确认 WebEngine 及其依赖齐全 |
| MSVC 编译器 | `D:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools` | 19.44.35230 | 可用；构建前用 `vcvars64.bat` 初始化环境 |
| Qt 5.15.2 | `D:\Qt\5.15.2\msvc2019_64` | 5.15.2 | 含 WebEngine，但项目要求 Qt 6，不作为目标版本 |
| JDK | `D:\Program Files\Java\jdk-17` | 17.0.12 LTS | 已安装；Android 构建以 `JAVA_HOME` 指向该目录，jdk-27 不用于 Gradle |
| Android SDK | `D:\Android\SDK` | platforms: 27、29、35、36、37.0；build-tools: 34.0.0、36.0.0 等 | 可用；AGP 构建时自动补齐 35 / 34.0.0 |
| Android NDK | `D:\Android\SDK\ndk\26.1.10909125`、`30.0.16248370` | r26 LTS、r30 | AGP 8.6.1 默认选 r26；独立交叉编译验证使用 r30 |
| Android CMake | `D:\Android\SDK\cmake\3.22.1`、`4.1.2` | 3.22.1、4.1.2 | AGP 构建自动安装并使用 3.22.1 |
| Gradle / AGP / Kotlin | Gradle Wrapper 8.9 / AGP 8.6.1 / Kotlin 2.0.21 | — | 已生成 Wrapper 并完成 `:app:assembleDebug` 与 `:app:testDebugUnitTest` |

**缺口处理方案（已与用户确认）**：

1. ~~由用户用 Qt Maintenance Tool 为 **Qt 6.11.1 (mingw_64)** 安装 `Qt WebEngine` 模块~~ 已解决：改用 **Qt 6.12.1 (`msvc2022_64`)** 套件；Qt 6.12 起 WebEngine 是独立的 Qt Extension Module，已由 Maintenance Tool 安装到该套件，并补装缺失的依赖模块 `qtwebchannel`、`qtpositioning`、`qttasktree`；桌面端已用 MSVC 2022 BuildTools 构建并验证。Qt 5.15.2 虽有该模块，但不符合"Qt 6"约束。
2. ~~由用户另装 JDK 17~~ 已完成：`D:\Program Files\Java\jdk-17`，构建时设置 `JAVA_HOME` 即可；保持 10.5 节锁定不变。
3. NDK 30 高于锁定下限 r25，NDK CMake 中显式设置 `CMAKE_CXX_STANDARD 17`；AGP 8.6.1 实际选用自带的 r26 LTS。
4. core 层（不依赖 Qt / Android）已实现并于 2026-11-29 用 MinGW 13.1.0 + CMake 3.30.5 构建通过；2026-12-05 又在 MSVC 19.44 + Qt 6.12.1 下重新构建，两套策略各 7 项测试全部通过。
5. Android 端已完整验证：用 NDK r30 Clang 21 独立交叉编译产出 `libjni.so`（arm64-v8a）并用 `llvm-nm` 确认 8 个 JNI 符号；随后以 JDK 17 + Gradle Wrapper 8.9 执行 `:app:assembleDebug` 与 `:app:testDebugUnitTest` 均成功，产出含 arm64-v8a / armeabi-v7a / x86_64 三 ABI 的 Debug APK。`android/local.properties` 为本地 SDK 路径配置，已加入 `.gitignore`，不提交。

### 10.7 两端骨架现状（2026-12-05）

- **共享 core**：`src/core` 已完成数据库、解析、渲染、调度与 `WordService`；SQL 只在 `database/`，HTML 解析只在 `parser/`。
- **桌面端**：`src/desktop` 已建 Qt 6 Widgets 骨架（`QtPlatformContext` / `WordAdapter` / `MainWindow` + `QWebEngineView`）。已用 **Qt 6.12.1 (`msvc2022_64`) + MSVC 2022 BuildTools** 完成配置、构建，`ctest` 两套策略各 7 项测试全部通过，并进行过桌面程序启动冒烟测试（WebEngine 进程正常拉起）。`CMakePresets.json` 提供 `desktop-msvc` 与 `desktop-msvc-retention` 两套预设。
- **Android 端**：`android/` 已建 Gradle + NDK 工程并通过 Debug APK 构建。HTTP 由 Kotlin `AndroidHttpTransport`（`HttpURLConnection`）经 JNI 注入 core；JNI 层只做 UTF-8/jstring 转换、线程附着与回调转发，并延迟释放存在未完成查询的 native 上下文。
- **测试**：core 7 项测试全通过；Android 单元测试 `UiFormatTest` 为纯 Kotlin，不依赖真机与网络，`testDebugUnitTest` 已通过。剩余 C/C++ 警告来自 vendored Gumbo 源码的 void*→enum 转换，不影响构建。

## 11. 构建与测试

- 桌面：使用 `CMakePresets.json` 的 `desktop-msvc` / `desktop-msvc-retention` 预设（Qt 6.12.1 `msvc2022_64` + MSVC 2022，先在 `vcvars64.bat` 环境内执行）：`cmake --preset desktop-msvc`、`cmake --build --preset desktop-msvc`、`ctest --preset desktop-msvc`；顶层 CMake 通过 `find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network WebEngineWidgets ...)` 引入依赖。
- Android：`android/` Gradle 工程，`externalNativeBuild.cmake` → `app/src/main/cpp/CMakeLists.txt` 编译 `src/core` + JNI 为 `.so`；`./gradlew :app:assembleDebug`、`./gradlew :app:testDebugUnitTest`。
- 测试重点：
  - parser：以 `samples/jade.html` 等 9 份样例验证词头、US/UK 音标 JSON、`AdvancedEC/EC/EE/WebDefinition` 出题释义（`ec` 按条拆分为数组、旧字符串兼容）、内容块与图标/链接重写、例句音频控件移除、例句筛选控件（`#filter` / `#filshow` / `#filhide`）整块移除（例句列表 `#sentenceSeg` 保留），以及"内容块不再写入 `<style>`"；
  - database：临时目录下测试 v5 建表、旧版 `words` 表重建、事务、JSON 存取与 `userdata.db` 注解/复习数据/出题设置/复习策略不丢失，以及 v1→v2、v2→v3 幂等迁移；
  - quiz：4 种题型题干/作答/判分（题型 2 拼写与释义全对才正确）、中文/英文释义模式、标准释义选取优先级、干扰项与考试词全部释义去重、选项数量与不足降级、缺释义/缺音频跳过、设置持久化；
  - 缓存策略：`request_log` 同日拦截、跨日放行、失败也记账、复习不写缓存、音标音频自动缓存；
  - scheduler：两种策略分别测试 `Again/Good` 二元判定边界（通过前进/增大、未通过回退/减小），并测试 `STEPS/RETENTION` 运行时切换时的档位映射（不超过当前档位天数的最高档）、确认前无副作用、事务回滚与 `review_strategy` 持久化；不测试手动评级路径；
  - render：完整 HTML 文档、内置词典样式表（关键规则齐全、图标为合法 `url(...)`、无远程资源）、受控交互脚本、旧缓存 `<style>` 与例句筛选控件剔除、音标音频本地优先/在线回退与无例句媒体标签；
  - 桌面适配层用 Qt Test；Android Kotlin 单元测试不依赖真机与真实网络。
- 新增第三方 C++ 依赖必须同时给出桌面 CMake 与 Android NDK CMake 接入方式并说明许可证。
- **中文版 MSVC + NMake Makefiles JOM 增量构建注意**：`cl.exe` 输出本地化的 `/showIncludes` 前缀（`注意: 包含文件:`），CMake 3.30 的 JOM 生成器无法识别，头文件（如 `src/core/include/core/model.h`）变更后不会触发依赖它的 `.cpp` 重编译，可能链接出结构体布局不一致的目标文件并在运行时崩溃。修改头文件后须清理构建目录中的 `.obj` 再完整重建；或者改用 Ninja 生成器。

## 12. 当前约定与后续确认

以下为本版文档中作出的默认选择，如与预期不符请提出调整：

- 项目整体采用 GPLv3（建议写作 `GPL-3.0-only`）；依赖许可证兼容性结论见第 10.4 节。
- 日期比较使用 UTC 日期（`YYYY-MM-DD`），所有时间存 ISO 8601 UTC；"同一天"按 UTC 日界计算。
- 音标文本 JSON 存入 `cache.db.words.phonetic`，不单独写文件；音标音频缓存文件命名为 `<word>_<name>.mp3`，`name` 取 JSON 中的 `UK` / `US`。
- 默认复习策略为 `STEPS`，用户可在设置页切换为 `RETENTION`（需确认）；切换时按当前档位天数映射到目标策略中不超过该天数的最高档，并事务更新 `review_plan`。
- 音标音频自动缓存到 cache 目录，例句音频与图片均不缓存；页面图标替换为应用内资源，外部图片与例句媒体在解析阶段过滤。
- "是否背诵"以 `userdata.db.review_plan` 是否有该单词行表示；加入后立即到期，移出只删计划行、保留注解与复习记录。查词页复选框与复习页列表复选框共享同一状态。
- "第一组释义"定义为按 `AdvancedEC → EC → EE → WebDefinition` 优先级取第一个非空释义组的首条标准释义：中文模式取 `ec[0]`、英文模式取 `ee`；若该组缺对应语言则继续查找后续组/元素。如希望把整组释义合并显示为一个选项，请在实现前确认。
- 英文释义模式不拆分 `ee`（保持 `definitions` 示例中的字符串形式）；缺少英文释义的单词在英文模式下不出题。
- 选择题干扰项与考试词 `definitions` 中的**全部** `ec`/`ee` 文本做去重比较（不只比对第一组释义），避免同一词的不同释义同时出现在选项中造成歧义。
- 不提供用户手动评级（无 Again/Hard/Good/Easy 按钮）；是否记住仅由测试结果确定。判分二元映射：全部正确（通过）→`Good(2)`、存在任一错误（不通过）→`Again(0)`；题型 2 必须拼写与释义选择全对才算通过。默写比较忽略首尾空格与大小写。
- 背单词优先出 `review_plan` 中到期单词，到期单词不足时按 `tick` 倒序从计划内补足；设置默认启用全部 4 种题型、中文释义、每题 4 个选项，保存在 `userdata.db.settings`（v2 迁移）。
