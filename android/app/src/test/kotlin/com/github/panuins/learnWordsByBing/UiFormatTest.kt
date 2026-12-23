package com.github.panuins.learnWordsByBing

import org.junit.Assert.assertEquals
import org.junit.Test

/** 纯 Kotlin 单元测试，不依赖真机、JNI 或网络。 */
class UiFormatTest {
    @Test
    fun reviewLabelUsesNoteWhenPresent() {
        val item = ReviewItem(
            word = "jade",
            note = "我的注解",
            dueAt = "2026-11-29T00:00:00Z",
            stage = 1,
            html = "",
            cached = true,
        )
        assertEquals("jade — 我的注解", UiFormat.reviewLabel(item))
    }

    @Test
    fun reviewLabelFallsBackToWord() {
        val item = ReviewItem("go", "", "2026-11-29T00:00:00Z", 0, "", false)
        assertEquals("go", UiFormat.reviewLabel(item))
    }

    @Test
    fun rewritesDesktopIconUrlsToAndroidAssets() {
        val html = "<img src=\"qrc:///wordhelper/arrow.png\">"
        assertEquals(
            "<img src=\"https://appassets.androidplatform.net/wordhelper/arrow.png\">",
            UiFormat.rewriteIconUrls(html),
        )
    }

    /** 词典样式表写死在 core 中，图标地址出现在 <style> 内，也要一并改写。 */
    @Test
    fun rewritesIconUrlsInsideStyleBlocks() {
        val html = "<style>.bigaud{background-image:url(qrc:///wordhelper/phonetic.png)}</style>"
        assertEquals(
            "<style>.bigaud{background-image:url(https://appassets.androidplatform.net/wordhelper/phonetic.png)}</style>",
            UiFormat.rewriteIconUrls(html),
        )
    }

    /** 页面基址必须是应用自己的 https 源，否则图标与在线音频会被浏览器拦截。 */
    @Test
    fun pageBaseUrlUsesAppAssetsOrigin() {
        assertEquals("https://appassets.androidplatform.net/", UiFormat.PAGE_BASE_URL)
    }
}
