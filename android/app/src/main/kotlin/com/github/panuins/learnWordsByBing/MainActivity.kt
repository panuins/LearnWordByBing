package com.github.panuins.learnWordsByBing

import android.content.Context
import android.net.Uri
import android.os.Bundle
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.ListView
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.lifecycleScope
import androidx.lifecycle.repeatOnLifecycle
import kotlinx.coroutines.launch
import java.io.ByteArrayInputStream
import java.io.File

/** 限制导航与子资源：仅允许内部查词链接、应用内图标、应用私有目录音频与受控必应音标音频。 */
private class ContentWebViewClient(
    context: Context,
    private val filesDirPath: String,
    private val onLookup: (String) -> Unit,
) : WebViewClient() {
    private val assets = context.assets

    override fun shouldOverrideUrlLoading(view: WebView?, request: WebResourceRequest?): Boolean {
        val url = request?.url
        if (url != null && url.scheme == "wordhelper" && url.host == "lookup") {
            url.getQueryParameter("word")?.takeIf { it.isNotEmpty() }?.let(onLookup)
        }
        // 拦截所有外部跳转
        return true
    }

    override fun shouldInterceptRequest(view: WebView?, request: WebResourceRequest?): WebResourceResponse? {
        val url: Uri = request?.url ?: return emptyResponse()
        val path = url.path.orEmpty()
        if (url.host == "appassets.androidplatform.net") {
            // 应用内图标：https://appassets.androidplatform.net/wordhelper/<name>
            if (path.startsWith("/wordhelper/")) {
                val name = path.removePrefix("/wordhelper/")
                return runCatching {
                    WebResourceResponse("image/png", null, assets.open("wordhelper/$name"))
                }.getOrElse { emptyResponse() }
            }
            // 本地音标音频：https://appassets.androidplatform.net/audio/<name>
            // 与页面同源，避免 file:// 子资源被浏览器按本地内容策略拦截。
            if (path.startsWith("/audio/")) {
                val name = path.removePrefix("/audio/")
                return runCatching {
                    WebResourceResponse("audio/mpeg", null, File(filesDirPath, "audio/$name").inputStream())
                }.getOrElse { emptyResponse() }
            }
        }
        if (url.scheme == "file" && path.startsWith(filesDirPath)) return null
        if ((url.scheme == "https" || url.scheme == "http") &&
            (url.host == "cn.bing.com" || url.host == "www.bing.com") &&
            path.startsWith("/dict/mediamp3")
        ) {
            return null
        }
        return emptyResponse()
    }

    private fun emptyResponse(): WebResourceResponse =
        WebResourceResponse("text/plain", "UTF-8", ByteArrayInputStream(ByteArray(0)))
}

class MainActivity : AppCompatActivity() {
    private lateinit var viewModel: MainViewModel
    private lateinit var webView: WebView
    private lateinit var wordEdit: EditText
    private lateinit var noteEdit: EditText
    private lateinit var statusText: TextView
    private lateinit var reviewListView: ListView
    private lateinit var reviewAdapter: ArrayAdapter<String>

    private var reviewItems: List<ReviewItem> = emptyList()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        viewModel = ViewModelProvider(this)[MainViewModel::class.java]

        wordEdit = findViewById(R.id.wordEdit)
        noteEdit = findViewById(R.id.noteEdit)
        statusText = findViewById(R.id.statusText)
        webView = findViewById(R.id.contentView)
        reviewListView = findViewById(R.id.reviewList)

        // 启用受控脚本（换页/折叠/展开/音标播放），远程图片等非受控资源由 WebViewClient 拦截。
        webView.settings.apply {
            javaScriptEnabled = true
            loadsImagesAutomatically = true
            allowFileAccess = true
            allowContentAccess = true
            @Suppress("DEPRECATION")
            allowFileAccessFromFileURLs = true
            // 页面基址为 file://，音频未缓存时会回退到 https://www.bing.com；需允许混合内容才能播放远程音频。
            mixedContentMode = WebSettings.MIXED_CONTENT_ALWAYS_ALLOW
            mediaPlaybackRequiresUserGesture = false
            setCacheMode(WebSettings.LOAD_NO_CACHE)
        }
        webView.webViewClient = ContentWebViewClient(this, filesDir.absolutePath) { word ->
            viewModel.lookup(word, false)
        }
        webView.loadDataWithBaseURL(
            UiFormat.PAGE_BASE_URL,
            "<html><body style='font-family:sans-serif;color:#888'>查询单词后显示释义</body></html>",
            "text/html",
            "UTF-8",
            null,
        )

        reviewAdapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, mutableListOf())
        reviewListView.adapter = reviewAdapter

        findViewById<Button>(R.id.lookupButton).setOnClickListener {
            viewModel.lookup(wordEdit.text.toString().trim(), false)
        }
        findViewById<Button>(R.id.refreshButton).setOnClickListener {
            viewModel.lookup(wordEdit.text.toString().trim(), true)
        }
        findViewById<Button>(R.id.saveNoteButton).setOnClickListener {
            viewModel.saveNote(wordEdit.text.toString().trim(), noteEdit.text.toString())
        }
        findViewById<Button>(R.id.reviewGoodButton).setOnClickListener {
            val word = selectedWordOrFirst()
            if (word.isEmpty()) {
                statusText.text = getString(R.string.select_review_word)
            } else {
                viewModel.submitReview(word, 2) // Good
            }
        }
        findViewById<Button>(R.id.refreshReviewButton).setOnClickListener {
            viewModel.refreshReviewList()
        }
        reviewListView.setOnItemClickListener { _, _, position, _ ->
            if (position in reviewItems.indices) {
                showReviewItem(reviewItems[position])
            }
        }

        lifecycleScope.launch {
            repeatOnLifecycle(Lifecycle.State.STARTED) {
                viewModel.state.collect { state ->
                    state.message.takeIf { it.isNotEmpty() }?.let { statusText.text = it }
                    if (state.html.isNotEmpty()) {
                        showHtml(state.html)
                        if (wordEdit.text.isBlank()) {
                            wordEdit.setText(state.word)
                        }
                    }
                }
            }
        }
        lifecycleScope.launch {
            repeatOnLifecycle(Lifecycle.State.STARTED) {
                viewModel.reviewItems.collect { items ->
                    reviewItems = items
                    reviewAdapter.clear()
                    reviewAdapter.addAll(items.map(UiFormat::reviewLabel))
                    reviewAdapter.notifyDataSetChanged()
                }
            }
        }
    }

    private fun selectedWordOrFirst(): String {
        val position = reviewListView.checkedItemPosition
        val index = if (position in reviewItems.indices) position else 0
        return reviewItems.getOrNull(index)?.word.orEmpty()
    }

    private fun showReviewItem(item: ReviewItem) {
        wordEdit.setText(item.word)
        noteEdit.setText(item.note)
        if (item.cached && item.html.isNotEmpty()) {
            showHtml(item.html)
        } else {
            statusText.text = getString(R.string.no_local_cache)
        }
    }

    private fun showHtml(html: String) {
        webView.loadDataWithBaseURL(
            // 基址必须是应用自己的 https 源：若用 file:// 页面源，浏览器会按“本地内容”策略
            // 拦截 appassets 图标与必应在线音频；不设基址则页面源为不透明源，同样被拦截。
            UiFormat.PAGE_BASE_URL,
            UiFormat.rewriteIconUrls(html),
            "text/html",
            "UTF-8",
            null,
        )
    }
}
