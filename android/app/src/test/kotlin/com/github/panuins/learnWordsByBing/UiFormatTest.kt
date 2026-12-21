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
}
