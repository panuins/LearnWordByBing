package com.github.panuins.learnWordsByBing

object UiFormat {
    fun reviewLabel(item: ReviewItem): String =
        if (item.note.isBlank()) item.word else "${item.word} — ${item.note}"
}
