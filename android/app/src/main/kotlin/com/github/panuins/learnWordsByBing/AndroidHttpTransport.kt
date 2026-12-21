package com.github.panuins.learnWordsByBing

import android.util.Log
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch

/**
 * 平台 HTTP 实现：用 HttpURLConnection 经 JNI 注入 core，NDK 侧不引入网络库。
 * 网络操作全部在 Dispatchers.IO，回调发生在协程线程，由 ViewModel 切回主线程更新 UI。
 */
class AndroidHttpTransport : HttpTransport {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun get(url: String, headers: Array<String>, callback: HttpCallback) {
        scope.launch {
            var statusCode = 0
            var body = ""
            var error = ""
            var connection: HttpURLConnection? = null
            try {
                connection = (URL(url).openConnection() as HttpURLConnection).apply {
                    connectTimeout = 15_000
                    readTimeout = 20_000
                    instanceFollowRedirects = true
                    for (i in headers.indices step 2) {
                        if (i + 1 < headers.size) {
                            setRequestProperty(headers[i], headers[i + 1])
                        }
                    }
                }
                statusCode = connection.responseCode
                val stream = if (statusCode in 200..299) {
                    connection.inputStream
                } else {
                    connection.errorStream
                }
                body = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() } ?: ""
            } catch (e: Exception) {
                error = e.message ?: e.toString()
                Log.w(TAG, "HTTP GET 失败: $error")
            } finally {
                connection?.disconnect()
            }
            callback.onResult(statusCode, body, error)
        }
    }

    override fun download(url: String, targetPath: String, callback: DownloadCallback) {
        scope.launch {
            var ok = false
            var error = ""
            var connection: HttpURLConnection? = null
            try {
                connection = (URL(url).openConnection() as HttpURLConnection).apply {
                    connectTimeout = 15_000
                    readTimeout = 20_000
                }
                val status = connection.responseCode
                if (status !in 200..299) {
                    error = "HTTP $status"
                } else {
                    val target = File(targetPath)
                    target.parentFile?.mkdirs()
                    connection.inputStream.use { input ->
                        target.outputStream().use { output -> input.copyTo(output) }
                    }
                    ok = true
                }
            } catch (e: Exception) {
                error = e.message ?: e.toString()
                Log.w(TAG, "音频下载失败: $error")
            } finally {
                connection?.disconnect()
            }
            callback.onResult(ok, error)
        }
    }

    private companion object {
        const val TAG = "lwwb"
    }
}
