package com.github.panuins.learnWordsByBing

object UiFormat {
    const val APP_ASSETS_ORIGIN = "https://appassets.androidplatform.net"

    /**
     * 词典页面基址：必须是应用自己的 https 源。
     * 若用 file:// 作为页面源，浏览器会按“本地内容”策略拦截 appassets 图标与必应在线音频；
     * 不设基址则页面源为不透明源，图标与本地音频同样会被拦截。
     */
    const val PAGE_BASE_URL = "$APP_ASSETS_ORIGIN/"

    fun reviewLabel(item: ReviewItem): String =
        if (item.note.isBlank()) item.word else "${item.word} — ${item.note}"

    /** core 生成 qrc:///wordhelper/ 图标；Android 端映射为 WebViewAssetLoader 域名。 */
    fun rewriteIconUrls(html: String): String =
        html.replace("qrc:///wordhelper/", "$APP_ASSETS_ORIGIN/wordhelper/")
}
