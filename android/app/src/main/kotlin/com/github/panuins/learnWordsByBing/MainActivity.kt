package com.github.panuins.learnWordsByBing

import android.os.Bundle
import android.webkit.WebSettings
import android.webkit.WebView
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

        // 内容只用于显示：禁用脚本、禁止自动加载远程图片；本地音频需允许 file 访问。
        webView.settings.apply {
            javaScriptEnabled = false
            loadsImagesAutomatically = false
            blockNetworkImage = true
            allowFileAccess = true
            allowContentAccess = true
            @Suppress("DEPRECATION")
            allowFileAccessFromFileURLs = true
            // 页面基址为 file://，音频未缓存时会回退到 https://www.bing.com；需允许混合内容才能播放远程音频。
            mixedContentMode = WebSettings.MIXED_CONTENT_ALWAYS_ALLOW
            mediaPlaybackRequiresUserGesture = false
            setCacheMode(WebSettings.LOAD_NO_CACHE)
        }
        webView.loadDataWithBaseURL(
            "file://${filesDir.absolutePath}/",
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
            "file://${filesDir.absolutePath}/", html, "text/html", "UTF-8", null,
        )
    }
}
