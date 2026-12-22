#pragma once

#include <QImage>
#include <QObject>
#include <QString>

#include <memory>

namespace qemubox {

enum class VideoFormat {
    Mp4,   // Default: H.264 MP4 (Native Windows Media Foundation, or FFmpeg)
    Webm,  // Open-source: WebM (VP9 via FFmpeg)
    Mkv,   // Open-source: Matroska (VP8/H.264 via FFmpeg)
    Ogv,   // Open-source: Ogg Theora (via FFmpeg)
    Avi    // Open-source: Motion JPEG AVI (Built-in pure C++, zero dependencies)
};

QString videoFormatExtension(VideoFormat fmt);
QString videoFormatDisplayName(VideoFormat fmt);

class VmVideoRecorder : public QObject {
    Q_OBJECT

public:
    explicit VmVideoRecorder(QObject* parent = nullptr);
    ~VmVideoRecorder() override;

    static QString findFfmpegBinary();

    bool start(const QString& outputPath,
               VideoFormat format,
               int width,
               int height,
               int fps,
               QString* errorOut = nullptr);

    bool writeFrame(const QImage& frame);
    void stop();

    bool isRecording() const { return m_recording; }
    QString outputPath() const { return m_outputPath; }
    qint64 framesWritten() const { return m_framesWritten; }

signals:
    void recordingError(const QString& message);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    bool m_recording = false;
    VideoFormat m_format = VideoFormat::Mp4;
    QString m_outputPath;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 24;
    qint64 m_framesWritten = 0;
};

} // namespace qemubox
