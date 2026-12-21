package com.github.panuins.learnWordsByBing

/**
 * JNI 入口集中在本文件；业务层只通过 [LwwbCore] 调用，不散落 native 声明。
 * 文件名对应类名 JniBridgeKt，JNI 符号形如 Java_com_github_panuins_learnWordsByBing_JniBridgeKt_xxx。
 */

interface HttpCallback {
    fun onResult(statusCode: Int, body: String, error: String)
}

interface DownloadCallback {
    fun onResult(ok: Boolean, error: String)
}

/** headers 为扁平数组：name0, value0, name1, value1, ... */
interface HttpTransport {
    fun get(url: String, headers: Array<String>, callback: HttpCallback)
    fun download(url: String, targetPath: String, callback: DownloadCallback)
}

interface LookupCallback {
    fun onResult(word: String, html: String, error: String)
}

data class ReviewItem(
    val word: String,
    val note: String,
    val dueAt: String,
    val stage: Int,
    val html: String,
    val cached: Boolean,
)

external fun nativeCreate(filesDir: String, transport: HttpTransport): Long
external fun nativeLookup(
    handle: Long,
    word: String,
    manualRefresh: Boolean,
    callback: LookupCallback,
)

external fun nativeSaveNote(handle: Long, word: String, note: String): String?
external fun nativeReviewList(handle: Long): Array<ReviewItem>
external fun nativeSubmitReview(handle: Long, word: String, grade: Int): String?
external fun nativeDestroy(handle: Long)

external fun nativeOnHttpResult(
    handle: Long,
    statusCode: Int,
    body: String,
    error: String,
)

external fun nativeOnDownloadResult(handle: Long, ok: Boolean, error: String)

/** C++ 侧创建并传入 native handle，回调时把结果转发回核心层。 */
class HttpCallbackProxy(private val nativeHandle: Long) : HttpCallback {
    override fun onResult(statusCode: Int, body: String, error: String) {
        nativeOnHttpResult(nativeHandle, statusCode, body, error)
    }
}

class DownloadCallbackProxy(private val nativeHandle: Long) : DownloadCallback {
    override fun onResult(ok: Boolean, error: String) {
        nativeOnDownloadResult(nativeHandle, ok, error)
    }
}
