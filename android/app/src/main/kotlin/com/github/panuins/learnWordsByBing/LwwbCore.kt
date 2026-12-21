package com.github.panuins.learnWordsByBing

/**
 * 共享 C++ 核心的 Kotlin 封装：持有 native handle，只做调用与生命周期管理。
 * 所有方法都可能在工作线程被调用，回调由 [LookupCallback] 异步送回。
 */
class LwwbCore private constructor(private val handle: Long) {
    companion object {
        init {
            System.loadLibrary("jni")
        }

        fun create(filesDir: String, transport: HttpTransport): LwwbCore {
            val handle = nativeCreate(filesDir, transport)
            require(handle != 0L) { "初始化核心失败" }
            return LwwbCore(handle)
        }
    }

    fun lookup(word: String, manualRefresh: Boolean, callback: LookupCallback) {
        nativeLookup(handle, word, manualRefresh, callback)
    }

    fun saveNote(word: String, note: String): String? = nativeSaveNote(handle, word, note)

    fun reviewList(): Array<ReviewItem> = nativeReviewList(handle)

    fun submitReview(word: String, grade: Int): String? =
        nativeSubmitReview(handle, word, grade)

    fun destroy() {
        nativeDestroy(handle)
    }
}
