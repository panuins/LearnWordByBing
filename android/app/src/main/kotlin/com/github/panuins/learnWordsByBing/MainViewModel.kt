package com.github.panuins.learnWordsByBing

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

data class UiState(
    val html: String = "",
    val word: String = "",
    val message: String = "",
)

/** UI 状态管理：协程调用 JNI 封装，页面只观察 StateFlow，不直接接触 native 或 SQL。 */
class MainViewModel(app: Application) : AndroidViewModel(app) {
    private val transport = AndroidHttpTransport()
    private val core = LwwbCore.create(app.filesDir.absolutePath, transport)

    private val _state = MutableStateFlow(UiState())
    val state: StateFlow<UiState> = _state

    private val _reviewItems = MutableStateFlow<List<ReviewItem>>(emptyList())
    val reviewItems: StateFlow<List<ReviewItem>> = _reviewItems

    init {
        refreshReviewList()
    }

    fun lookup(word: String, manualRefresh: Boolean) {
        if (word.isBlank()) {
            _state.value = _state.value.copy(message = "请输入单词")
            return
        }
        viewModelScope.launch {
            val (resultWord, html, error) = suspendCancellableCoroutine<Triple<String, String, String>> {
                continuation ->
                core.lookup(word, manualRefresh, object : LookupCallback {
                    override fun onResult(w: String, resultHtml: String, resultError: String) {
                        continuation.resume(Triple(w, resultHtml, resultError))
                    }
                })
            }
            _state.value = UiState(html, resultWord, error.ifEmpty { "查询完成" })
            refreshReviewList()
        }
    }

    fun saveNote(word: String, note: String) {
        viewModelScope.launch(Dispatchers.IO) {
            val error = core.saveNote(word, note)
            _state.value = _state.value.copy(message = error ?: "注解已保存")
            refreshReviewList()
        }
    }

    fun submitReview(word: String, grade: Int) {
        viewModelScope.launch(Dispatchers.IO) {
            val error = core.submitReview(word, grade)
            _state.value = _state.value.copy(message = error ?: "复习已记录")
            refreshReviewList()
        }
    }

    fun refreshReviewList() {
        viewModelScope.launch(Dispatchers.IO) {
            runCatching { core.reviewList().toList() }
                .onSuccess { _reviewItems.value = it }
                .onFailure {
                    _state.value = _state.value.copy(message = it.message ?: "读取复习列表失败")
                }
        }
    }

    override fun onCleared() {
        core.destroy()
        super.onCleared()
    }
}
