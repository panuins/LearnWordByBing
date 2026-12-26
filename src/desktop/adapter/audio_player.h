#pragma once

#include <memory>
#include <QString>

class QuizAudioBackend;

// 桌面端内置音标音频播放器（不打开外部播放器）。
// 仅负责播放本地缓存的 mp3；后端按平台选择：
// - Windows：MCI（winmm）
// - Linux：Qt Multimedia（可用时）；否则回退 WebEngine WebView
// - 其它 PC 系统：WebEngine WebView
class QuizAudioPlayer {
public:
    QuizAudioPlayer();
    ~QuizAudioPlayer();

    QuizAudioPlayer(const QuizAudioPlayer&) = delete;
    QuizAudioPlayer& operator=(const QuizAudioPlayer&) = delete;

    // 播放本地文件；重复调用会从开头重新播放。
    bool play(const QString& filePath, QString* error = nullptr);
    void stop();

private:
    std::unique_ptr<QuizAudioBackend> m_backend;
};
