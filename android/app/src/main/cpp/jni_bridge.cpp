#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/model.h"
#include "core/platform.h"
#include "core/word_service.h"

// 本文件只做 jstring/UTF-8 转换、线程附着与回调转发；业务规则全部在 core。
namespace {

constexpr const char* kTag = "WordHelper";
JavaVM* g_vm = nullptr;
jobject g_classLoader = nullptr;  // FindClass 在非 Java 线程上失效，缓存应用类加载器

std::mutex g_callbackMutex;
std::atomic<jlong> g_nextCallbackId{1};
std::map<jlong, std::function<void(WordHelper::HttpResult)>> g_httpCallbacks;
std::map<jlong, std::function<void(bool, std::string)>> g_downloadCallbacks;

JNIEnv* attachJni() {
    if (g_vm == nullptr) {
        return nullptr;
    }
    JNIEnv* env = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) {
        return env;
    }
    if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
        return nullptr;
    }
    return env;
}

// 用 String.getBytes("UTF-8") 避免 NewStringUTF 的 Modified UTF-8 差异。
std::string jstringToUtf8(JNIEnv* env, jstring value) {
    if (env == nullptr || value == nullptr) {
        return {};
    }
    jclass stringClass = env->FindClass("java/lang/String");
    jmethodID getBytes = env->GetMethodID(stringClass, "getBytes", "(Ljava/lang/String;)[B");
    jstring charset = env->NewStringUTF("UTF-8");
    auto* bytes = static_cast<jbyteArray>(env->CallObjectMethod(value, getBytes, charset));
    env->DeleteLocalRef(charset);
    if (bytes == nullptr) {
        env->ExceptionClear();
        env->DeleteLocalRef(stringClass);
        return {};
    }
    const jsize size = env->GetArrayLength(bytes);
    std::string out(static_cast<size_t>(size), '\0');
    if (size > 0) {
        env->GetByteArrayRegion(bytes, 0, size, reinterpret_cast<jbyte*>(&out[0]));
    }
    env->DeleteLocalRef(bytes);
    env->DeleteLocalRef(stringClass);
    return out;
}

jstring utf8ToJstring(JNIEnv* env, const std::string& value) {
    jclass stringClass = env->FindClass("java/lang/String");
    jmethodID ctor = env->GetMethodID(stringClass, "<init>", "([BLjava/lang/String;)V");
    jstring charset = env->NewStringUTF("UTF-8");
    jbyteArray bytes = env->NewByteArray(static_cast<jsize>(value.size()));
    if (!value.empty()) {
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(value.size()),
                                reinterpret_cast<const jbyte*>(value.data()));
    }
    jstring result = static_cast<jstring>(env->NewObject(stringClass, ctor, bytes, charset));
    env->DeleteLocalRef(bytes);
    env->DeleteLocalRef(charset);
    env->DeleteLocalRef(stringClass);
    return result;
}

// 通过应用类加载器查找类，保证从 AttachCurrentThread 附着的线程也能拿到 Kotlin 类。
jclass findAppClass(JNIEnv* env, const char* name) {
    if (g_classLoader == nullptr) {
        return env->FindClass(name);
    }
    jclass loaderClass = env->FindClass("java/lang/ClassLoader");
    jmethodID loadClass =
        env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring jname = env->NewStringUTF(name);
    auto* result = static_cast<jclass>(env->CallObjectMethod(g_classLoader, loadClass, jname));
    env->DeleteLocalRef(jname);
    env->DeleteLocalRef(loaderClass);
    if (result == nullptr) {
        env->ExceptionClear();
    }
    return result;
}

void takeHttpCallback(jlong id, std::function<void(WordHelper::HttpResult)>* out) {
    std::lock_guard<std::mutex> lock(g_callbackMutex);
    auto it = g_httpCallbacks.find(id);
    if (it == g_httpCallbacks.end()) {
        return;
    }
    *out = std::move(it->second);
    g_httpCallbacks.erase(it);
}

void takeDownloadCallback(jlong id, std::function<void(bool, std::string)>* out) {
    std::lock_guard<std::mutex> lock(g_callbackMutex);
    auto it = g_downloadCallbacks.find(id);
    if (it == g_downloadCallbacks.end()) {
        return;
    }
    *out = std::move(it->second);
    g_downloadCallbacks.erase(it);
}

// Kotlin 侧 HttpTransport 的 C++ 适配实现：仅转发调用与结果，不做任何网络逻辑。
class JniHttpClient : public WordHelper::HttpClient {
public:
    JniHttpClient(JavaVM* vm, jobject transport) : vm_(vm), transport_(transport) {}

    void get(const std::string& url,
             const std::vector<std::pair<std::string, std::string>>& headers,
             std::function<void(WordHelper::HttpResult)> callback) override {
        JNIEnv* env = attachJni();
        if (env == nullptr || transport_ == nullptr) {
            callback({0, {}, "JNI 环境不可用"});
            return;
        }
        const jlong id = g_nextCallbackId.fetch_add(1);
        {
            std::lock_guard<std::mutex> lock(g_callbackMutex);
            g_httpCallbacks[id] = std::move(callback);
        }

        jclass transportClass = env->GetObjectClass(transport_);
        jmethodID getMethod = env->GetMethodID(
            transportClass, "get",
            "(Ljava/lang/String;[Ljava/lang/String;Lcom/github/panuins/learnWordsByBing/HttpCallback;)V");
        jclass proxyClass = findAppClass(env, "com/github/panuins/learnWordsByBing/HttpCallbackProxy");
        jmethodID proxyCtor = env->GetMethodID(proxyClass, "<init>", "(J)V");
        jobject proxy = env->NewObject(proxyClass, proxyCtor, id);

        jclass stringClass = env->FindClass("java/lang/String");
        jobjectArray headerArray = env->NewObjectArray(
            static_cast<jsize>(headers.size() * 2), stringClass, nullptr);
        for (size_t i = 0; i < headers.size(); ++i) {
            jstring name = utf8ToJstring(env, headers[i].first);
            jstring value = utf8ToJstring(env, headers[i].second);
            env->SetObjectArrayElement(headerArray, static_cast<jsize>(i * 2), name);
            env->SetObjectArrayElement(headerArray, static_cast<jsize>(i * 2 + 1), value);
            env->DeleteLocalRef(name);
            env->DeleteLocalRef(value);
        }

        jstring jurl = utf8ToJstring(env, url);
        env->CallVoidMethod(transport_, getMethod, jurl, headerArray, proxy);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            std::function<void(WordHelper::HttpResult)> failed;
            takeHttpCallback(id, &failed);
            if (failed) {
                failed({0, {}, "调用 Kotlin HTTP 客户端失败"});
            }
        }
        env->DeleteLocalRef(jurl);
        env->DeleteLocalRef(headerArray);
        env->DeleteLocalRef(proxy);
        env->DeleteLocalRef(proxyClass);
        env->DeleteLocalRef(transportClass);
        (void)vm_;
    }

    void download(const std::string& url, const std::string& targetPath,
                  std::function<void(bool, std::string)> callback) override {
        JNIEnv* env = attachJni();
        if (env == nullptr || transport_ == nullptr) {
            callback(false, "JNI 环境不可用");
            return;
        }
        const jlong id = g_nextCallbackId.fetch_add(1);
        {
            std::lock_guard<std::mutex> lock(g_callbackMutex);
            g_downloadCallbacks[id] = std::move(callback);
        }

        jclass transportClass = env->GetObjectClass(transport_);
        jmethodID downloadMethod = env->GetMethodID(
            transportClass, "download",
            "(Ljava/lang/String;Ljava/lang/String;Lcom/github/panuins/learnWordsByBing/DownloadCallback;)V");
        jclass proxyClass = findAppClass(env, "com/github/panuins/learnWordsByBing/DownloadCallbackProxy");
        jmethodID proxyCtor = env->GetMethodID(proxyClass, "<init>", "(J)V");
        jobject proxy = env->NewObject(proxyClass, proxyCtor, id);

        jstring jurl = utf8ToJstring(env, url);
        jstring jpath = utf8ToJstring(env, targetPath);
        env->CallVoidMethod(transport_, downloadMethod, jurl, jpath, proxy);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            std::function<void(bool, std::string)> failed;
            takeDownloadCallback(id, &failed);
            if (failed) {
                failed(false, "调用 Kotlin 下载客户端失败");
            }
        }
        env->DeleteLocalRef(jpath);
        env->DeleteLocalRef(jurl);
        env->DeleteLocalRef(proxy);
        env->DeleteLocalRef(proxyClass);
        env->DeleteLocalRef(transportClass);
    }

private:
    JavaVM* vm_;
    jobject transport_;  // AndroidPlatformContext 持有的全局引用
};

class AndroidPlatformContext : public WordHelper::PlatformContext {
public:
    AndroidPlatformContext(std::string filesDir, JavaVM* vm, jobject transportGlobal)
        : filesDir_(std::move(filesDir)),
          transportGlobal_(transportGlobal),
          httpClient_(vm, transportGlobal) {}

    ~AndroidPlatformContext() override {
        if (transportGlobal_ != nullptr && g_vm != nullptr) {
            JNIEnv* env = attachJni();
            if (env != nullptr) {
                env->DeleteGlobalRef(transportGlobal_);
            }
        }
    }

    std::string cacheDbPath() const override { return filesDir_ + "/cache.db"; }
    std::string userDataDbPath() const override { return filesDir_ + "/userdata.db"; }
    std::string phoneticsDir() const override { return filesDir_ + "/phonetics"; }
    std::string audioCacheDir() const override { return filesDir_ + "/audio"; }

    std::string audioUrl(const std::string& file) const override {
        if (file.rfind("http://", 0) == 0 || file.rfind("https://", 0) == 0) {
            return file;
        }
        return std::string("https://www.bing.com") +
               (file.empty() || file[0] != '/' ? "/" : "") + file;
    }

    std::string audioPlaybackUrl(const std::string& localPath) const override {
        // 页面基址是应用自己的 https 源（appassets，见 UiFormat.APP_ASSETS_ORIGIN），
        // 本地音标音频也通过同一源提供：file:// 子资源会被浏览器按“本地内容”策略拦截。
        const size_t slash = localPath.find_last_of('/');
        const std::string name =
            slash == std::string::npos ? localPath : localPath.substr(slash + 1);
        return std::string("https://appassets.androidplatform.net/audio/") + name;
    }

    void log(WordHelper::LogLevel level, const std::string& message) const override {
        int priority = ANDROID_LOG_INFO;
        switch (level) {
            case WordHelper::LogLevel::Debug: priority = ANDROID_LOG_DEBUG; break;
            case WordHelper::LogLevel::Info: priority = ANDROID_LOG_INFO; break;
            case WordHelper::LogLevel::Warning: priority = ANDROID_LOG_WARN; break;
            case WordHelper::LogLevel::Error: priority = ANDROID_LOG_ERROR; break;
        }
        __android_log_print(priority, kTag, "%s", message.c_str());
    }

    WordHelper::HttpClient& httpClient() const override { return httpClient_; }

private:
    std::string filesDir_;
    jobject transportGlobal_;
    mutable JniHttpClient httpClient_;
};

struct NativeContext {
    NativeContext(std::string filesDir, jobject transportGlobal)
        : platform(std::move(filesDir), g_vm, transportGlobal), service(platform) {}

    // destroy() 可能早于异步查询回调到达；延迟释放，避免回调访问已析构的 service。
    std::atomic<int> pendingLookups{0};
    std::atomic<bool> destroyRequested{false};

    AndroidPlatformContext platform;
    WordHelper::WordService service;
};

NativeContext* asContext(jlong handle) {
    return reinterpret_cast<NativeContext*>(handle);
}

}  // namespace

extern "C" jint JNI_OnLoad(JavaVM* vm, void*) {
    g_vm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        return JNI_ERR;
    }
    jclass bridgeClass = env->FindClass("com/github/panuins/learnWordsByBing/JniBridgeKt");
    if (bridgeClass != nullptr) {
        jclass loaderClass = env->FindClass("java/lang/ClassLoader");
        jmethodID getClassLoader =
            env->GetMethodID(loaderClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
        jobject loader = env->CallObjectMethod(bridgeClass, getClassLoader);
        if (loader != nullptr) {
            g_classLoader = env->NewGlobalRef(loader);
            env->DeleteLocalRef(loader);
        }
        env->DeleteLocalRef(loaderClass);
        env->DeleteLocalRef(bridgeClass);
    }
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeCreate(JNIEnv* env, jclass, jstring filesDir,
                                               jobject transport) {
    if (transport == nullptr) {
        return 0;
    }
    jobject transportGlobal = env->NewGlobalRef(transport);
    auto* context = new NativeContext(jstringToUtf8(env, filesDir), transportGlobal);
    return reinterpret_cast<jlong>(context);
}

extern "C" JNIEXPORT void JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeLookup(JNIEnv* env, jclass, jlong handle,
                                               jstring word, jboolean manualRefresh,
                                               jobject callback) {
    NativeContext* context = asContext(handle);
    if (context == nullptr || callback == nullptr) {
        return;
    }
    jobject callbackGlobal = env->NewGlobalRef(callback);
    const std::string request = jstringToUtf8(env, word);
    context->pendingLookups.fetch_add(1, std::memory_order_acq_rel);
    context->service.lookup(
        request, manualRefresh == JNI_TRUE,
        [context, callbackGlobal](std::optional<WordHelper::WordEntry> entry, std::string error) {
            auto finish = [context]() {
                const int previous =
                    context->pendingLookups.fetch_sub(1, std::memory_order_acq_rel);
                if (previous == 1 &&
                    context->destroyRequested.load(std::memory_order_acquire)) {
                    delete context;
                }
            };
            JNIEnv* workerEnv = attachJni();
            if (workerEnv == nullptr) {
                if (g_vm != nullptr) {
                    // 无法取得 JNIEnv 时只能泄漏全局引用，避免崩溃；进程退出后由系统回收。
                    __android_log_print(ANDROID_LOG_ERROR, kTag, "无法附着 JNI 线程，丢弃回调");
                }
                finish();
                return;
            }
            jclass callbackClass = findAppClass(workerEnv, "com/github/panuins/learnWordsByBing/LookupCallback");
            jmethodID onResult = workerEnv->GetMethodID(
                callbackClass, "onResult",
                "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
            std::string html;
            if (entry.has_value()) {
                html = context->service.renderHtml(*entry);
            }
            jstring jword = utf8ToJstring(workerEnv, entry.has_value() ? entry->word : "");
            jstring jhtml = utf8ToJstring(workerEnv, html);
            jstring jerror = utf8ToJstring(workerEnv, error);
            workerEnv->CallVoidMethod(callbackGlobal, onResult, jword, jhtml, jerror);
            if (workerEnv->ExceptionCheck()) {
                workerEnv->ExceptionDescribe();
                workerEnv->ExceptionClear();
            }
            workerEnv->DeleteLocalRef(jerror);
            workerEnv->DeleteLocalRef(jhtml);
            workerEnv->DeleteLocalRef(jword);
            workerEnv->DeleteLocalRef(callbackClass);
            workerEnv->DeleteGlobalRef(callbackGlobal);
            finish();
        });
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeSaveNote(JNIEnv* env, jclass, jlong handle,
                                                 jstring word, jstring note) {
    NativeContext* context = asContext(handle);
    if (context == nullptr) {
        return utf8ToJstring(env, "核心未初始化");
    }
    std::string error;
    context->service.saveNote(jstringToUtf8(env, word), jstringToUtf8(env, note), &error);
    return error.empty() ? nullptr : utf8ToJstring(env, error);
}

extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeReviewList(JNIEnv* env, jclass, jlong handle) {
    NativeContext* context = asContext(handle);
    jclass itemClass = findAppClass(env, "com/github/panuins/learnWordsByBing/ReviewItem");
    if (itemClass == nullptr) {
        return nullptr;
    }
    jmethodID itemCtor = env->GetMethodID(
        itemClass, "<init>",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;Z)V");
    std::vector<WordHelper::WordSummary> summaries;
    if (context != nullptr) {
        std::string error;
        summaries = context->service.reviewList(&error);
        if (!error.empty()) {
            __android_log_print(ANDROID_LOG_WARN, kTag, "reviewList: %s", error.c_str());
        }
    }
    jobjectArray result =
        env->NewObjectArray(static_cast<jsize>(summaries.size()), itemClass, nullptr);
    for (size_t i = 0; i < summaries.size(); ++i) {
        const WordHelper::WordSummary& item = summaries[i];
        jstring jword = utf8ToJstring(env, item.word);
        jstring jnote = utf8ToJstring(env, item.note);
        jstring jdue = utf8ToJstring(env, item.dueAt);
        jstring jhtml = utf8ToJstring(env, item.html);
        jobject javaItem = env->NewObject(itemClass, itemCtor, jword, jnote, jdue,
                                          static_cast<jint>(item.stage), jhtml,
                                          item.cached ? JNI_TRUE : JNI_FALSE);
        env->SetObjectArrayElement(result, static_cast<jsize>(i), javaItem);
        env->DeleteLocalRef(javaItem);
        env->DeleteLocalRef(jhtml);
        env->DeleteLocalRef(jdue);
        env->DeleteLocalRef(jnote);
        env->DeleteLocalRef(jword);
    }
    env->DeleteLocalRef(itemClass);
    return result;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeSubmitReview(JNIEnv* env, jclass, jlong handle,
                                                     jstring word, jint grade) {
    NativeContext* context = asContext(handle);
    if (context == nullptr) {
        return utf8ToJstring(env, "核心未初始化");
    }
    std::string error;
    context->service.submitReview(jstringToUtf8(env, word),
                                  static_cast<WordHelper::ReviewGrade>(grade), &error);
    return error.empty() ? nullptr : utf8ToJstring(env, error);
}

extern "C" JNIEXPORT void JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeDestroy(JNIEnv*, jclass, jlong handle) {
    NativeContext* context = asContext(handle);
    if (context == nullptr) {
        return;
    }
    context->destroyRequested.store(true, std::memory_order_release);
    if (context->pendingLookups.load(std::memory_order_acquire) == 0) {
        delete context;
    }
    // 否则由最后一个查询回调负责释放。
}

// Kotlin 回调代理把结果交还给保存在全局表中的 C++ std::function。
extern "C" JNIEXPORT void JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeOnHttpResult(JNIEnv* env, jclass, jlong id,
                                                     jint statusCode, jstring body,
                                                     jstring error) {
    std::function<void(WordHelper::HttpResult)> callback;
    takeHttpCallback(id, &callback);
    if (!callback) {
        return;
    }
    WordHelper::HttpResult result;
    result.statusCode = statusCode;
    result.body = jstringToUtf8(env, body);
    result.error = jstringToUtf8(env, error);
    callback(std::move(result));
}

extern "C" JNIEXPORT void JNICALL
Java_com_github_panuins_learnWordsByBing_JniBridgeKt_nativeOnDownloadResult(JNIEnv* env, jclass, jlong id,
                                                         jboolean ok, jstring error) {
    std::function<void(bool, std::string)> callback;
    takeDownloadCallback(id, &callback);
    if (!callback) {
        return;
    }
    callback(ok == JNI_TRUE, jstringToUtf8(env, error));
}
