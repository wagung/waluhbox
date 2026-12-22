#include "core/VmVideoRecorder.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#endif

namespace qemubox {

QString videoFormatExtension(VideoFormat fmt) {
    switch (fmt) {
    case VideoFormat::Mp4:  return QStringLiteral("mp4");
    case VideoFormat::Webm: return QStringLiteral("webm");
    case VideoFormat::Mkv:  return QStringLiteral("mkv");
    case VideoFormat::Ogv:  return QStringLiteral("ogv");
    case VideoFormat::Avi:  return QStringLiteral("avi");
    }
    return QStringLiteral("mp4");
}

QString videoFormatDisplayName(VideoFormat fmt) {
    switch (fmt) {
    case VideoFormat::Mp4:  return QStringLiteral("MP4 (H.264 — Default)");
    case VideoFormat::Webm: return QStringLiteral("WebM (VP9 Open-Source)");
    case VideoFormat::Mkv:  return QStringLiteral("MKV (Matroska Open-Source)");
    case VideoFormat::Ogv:  return QStringLiteral("OGV (Ogg Theora Open-Source)");
    case VideoFormat::Avi:  return QStringLiteral("AVI (Motion JPEG Open-Source — Built-in)");
    }
    return QStringLiteral("MP4");
}

namespace {

// Minimal, standards-compliant RIFF AVI 1.0 Motion-JPEG writer (zero external dependencies)
class MjpegAviWriter {
public:
    bool open(const QString& path, int width, int height, int fps) {
        m_width = width;
        m_height = height;
        m_fps = qMax(1, fps);
        m_frameOffsets.clear();
        m_frameSizes.clear();
        m_maxFrameSize = 0;

        m_file.setFileName(path);
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
        }

        // Write placeholder header (224 bytes), finalized on close()
        QByteArray placeholder(224, '\0');
        m_file.write(placeholder);
        m_moviListDataStart = m_file.pos();
        // "movi" FourCC inside LIST
        m_file.write("movi", 4);
        return true;
    }

    bool writeFrame(const QImage& img) {
        if (!m_file.isOpen()) return false;

        QByteArray jpeg;
        QBuffer buf(&jpeg);
        buf.open(QIODevice::WriteOnly);
        if (!img.save(&buf, "JPG", 85)) {
            return false;
        }

        const quint32 relOffset = static_cast<quint32>(m_file.pos() - m_moviListDataStart);
        const quint32 size = static_cast<quint32>(jpeg.size());

        // Chunk: "00dc" + size + data + optional pad byte
        m_file.write("00dc", 4);
        writeU32(size);
        m_file.write(jpeg);
        if (size & 1U) {
            const char zero = 0;
            m_file.write(&zero, 1);
        }

        m_frameOffsets.push_back(relOffset);
        m_frameSizes.push_back(size);
        if (size > m_maxFrameSize) m_maxFrameSize = size;
        return true;
    }

    void close() {
        if (!m_file.isOpen()) return;

        const qint64 moviEnd = m_file.pos();
        const quint32 moviListSize = static_cast<quint32>(moviEnd - m_moviListDataStart);

        // Write idx1 chunk
        const quint32 numFrames = static_cast<quint32>(m_frameOffsets.size());
        m_file.write("idx1", 4);
        writeU32(numFrames * 16U);
        for (quint32 i = 0; i < numFrames; ++i) {
            m_file.write("00dc", 4);
            writeU32(0x10U); // AVIIF_KEYFRAME
            writeU32(m_frameOffsets[i]);
            writeU32(m_frameSizes[i]);
        }

        const qint64 fileEnd = m_file.pos();
        const quint32 riffSize = static_cast<quint32>(fileEnd - 8);
        const quint32 microSecPerFrame = static_cast<quint32>(1000000 / m_fps);

        // Rewrite full RIFF/AVI header at offset 0 (exact 224 bytes)
        m_file.seek(0);
        m_file.write("RIFF", 4);
        writeU32(riffSize);
        m_file.write("AVI ", 4);

        // LIST hdrl (size = 204 - 8 = 196? Let's compute exact bytes)
        // hdrl payload: "hdrl"(4) + avih(8+56=64) + LIST strl(8 + "strl"(4) + strh(8+56=64) + strf(8+40=48) = 124) = 192
        m_file.write("LIST", 4);
        writeU32(192U);
        m_file.write("hdrl", 4);

        // avih (56 bytes)
        m_file.write("avih", 4);
        writeU32(56U);
        writeU32(microSecPerFrame);
        writeU32(m_maxFrameSize * static_cast<quint32>(m_fps));
        writeU32(0);
        writeU32(0x10U); // AVIF_HASINDEX
        writeU32(numFrames);
        writeU32(0);
        writeU32(1); // streams
        writeU32(m_maxFrameSize);
        writeU32(static_cast<quint32>(m_width));
        writeU32(static_cast<quint32>(m_height));
        writeU32(0); writeU32(0); writeU32(0); writeU32(0);

        // LIST strl (116 bytes payload: "strl"(4) + strh(64) + strf(48))
        m_file.write("LIST", 4);
        writeU32(116U);
        m_file.write("strl", 4);

        // strh (56 bytes)
        m_file.write("strh", 4);
        writeU32(56U);
        m_file.write("vids", 4);
        m_file.write("MJPG", 4);
        writeU32(0); // flags
        writeU16(0); writeU16(0); // priority, language
        writeU32(0); // initial frames
        writeU32(1); // scale
        writeU32(static_cast<quint32>(m_fps)); // rate
        writeU32(0); // start
        writeU32(numFrames); // length
        writeU32(m_maxFrameSize);
        writeU32(0xFFFFFFFFU); // quality
        writeU32(0); // sample size
        writeU16(0); writeU16(0);
        writeU16(static_cast<quint16>(m_width));
        writeU16(static_cast<quint16>(m_height));

        // strf BITMAPINFOHEADER (40 bytes)
        m_file.write("strf", 4);
        writeU32(40U);
        writeU32(40U);
        writeU32(static_cast<quint32>(m_width));
        writeU32(static_cast<quint32>(m_height));
        writeU16(1);  // planes
        writeU16(24); // bitcount
        m_file.write("MJPG", 4);
        writeU32(static_cast<quint32>(m_width * m_height * 3));
        writeU32(0); writeU32(0); writeU32(0); writeU32(0);

        // LIST movi header (8 bytes -> brings us to exact byte 224!)
        m_file.write("LIST", 4);
        writeU32(moviListSize);

        m_file.flush();
        m_file.close();
    }

private:
    void writeU32(quint32 v) {
        m_file.write(reinterpret_cast<const char*>(&v), 4);
    }
    void writeU16(quint16 v) {
        m_file.write(reinterpret_cast<const char*>(&v), 2);
    }

    QFile m_file;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 24;
    qint64 m_moviListDataStart = 0;
    quint32 m_maxFrameSize = 0;
    std::vector<quint32> m_frameOffsets;
    std::vector<quint32> m_frameSizes;
};

#ifdef _WIN32
// Native Windows Media Foundation H.264 MP4 Writer (zero external dependencies)
class MediaFoundationMp4Writer {
public:
    ~MediaFoundationMp4Writer() { close(); }

    bool open(const QString& path, int width, int height, int fps, QString* errorOut) {
        m_width = width;
        m_height = height;
        m_fps = qMax(1, fps);
        m_frameDuration = 10000000LL / m_fps; // 100-nanosecond units
        m_rtStart = 0;

        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        m_comInitialized = SUCCEEDED(hr);

        hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QStringLiteral("MFStartup gagal (0x%1)").arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            return false;
        }
        m_mfStarted = true;

        IMFAttributes* attrs = nullptr;
        MFCreateAttributes(&attrs, 1);
        if (attrs) {
            attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        }

        const std::wstring wpath = path.toStdWString();
        hr = MFCreateSinkWriterFromURL(wpath.c_str(), nullptr, attrs, &m_sinkWriter);
        if (attrs) attrs->Release();
        if (FAILED(hr) || !m_sinkWriter) {
            if (errorOut) *errorOut = QStringLiteral("MFCreateSinkWriterFromURL gagal (0x%1)").arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            close();
            return false;
        }

        // Output type: H.264
        IMFMediaType* outType = nullptr;
        hr = MFCreateMediaType(&outType);
        if (SUCCEEDED(hr)) {
            outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
            outType->SetUINT32(MF_MT_AVG_BITRATE, 4000000); // 4 Mbps
            outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            MFSetAttributeSize(outType, MF_MT_FRAME_SIZE, static_cast<UINT32>(m_width), static_cast<UINT32>(m_height));
            MFSetAttributeRatio(outType, MF_MT_FRAME_RATE, static_cast<UINT32>(m_fps), 1);
            MFSetAttributeRatio(outType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            hr = m_sinkWriter->AddStream(outType, &m_streamIndex);
            outType->Release();
        }
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QStringLiteral("Gagal menambahkan stream H.264 MP4 (0x%1)").arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            close();
            return false;
        }

        // Input type: RGB32 (top-down)
        IMFMediaType* inType = nullptr;
        hr = MFCreateMediaType(&inType);
        if (SUCCEEDED(hr)) {
            inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
            inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            MFSetAttributeSize(inType, MF_MT_FRAME_SIZE, static_cast<UINT32>(m_width), static_cast<UINT32>(m_height));
            MFSetAttributeRatio(inType, MF_MT_FRAME_RATE, static_cast<UINT32>(m_fps), 1);
            MFSetAttributeRatio(inType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            inType->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(m_width * 4));
            hr = m_sinkWriter->SetInputMediaType(m_streamIndex, inType, nullptr);
            inType->Release();
        }
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QStringLiteral("Gagal mengatur format input RGB32 (0x%1)").arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            close();
            return false;
        }

        hr = m_sinkWriter->BeginWriting();
        if (FAILED(hr)) {
            if (errorOut) *errorOut = QStringLiteral("BeginWriting MP4 gagal (0x%1)").arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            close();
            return false;
        }

        return true;
    }

    bool writeFrame(const QImage& img) {
        if (!m_sinkWriter) return false;

        const DWORD stride = static_cast<DWORD>(m_width * 4);
        const DWORD bufSize = stride * static_cast<DWORD>(m_height);

        IMFMediaBuffer* buffer = nullptr;
        HRESULT hr = MFCreateMemoryBuffer(bufSize, &buffer);
        if (FAILED(hr)) return false;

        BYTE* dst = nullptr;
        hr = buffer->Lock(&dst, nullptr, nullptr);
        if (SUCCEEDED(hr)) {
            // Media Foundation RGB32 expects bottom-up when default stride is ignored by some codecs;
            // writing bottom-up or top-down: we set positive stride (top-down), copy line-by-line cleanly.
            for (int y = 0; y < m_height; ++y) {
                std::memcpy(dst + static_cast<size_t>(y) * stride, img.constScanLine(y), stride);
            }
            buffer->Unlock();
            buffer->SetCurrentLength(bufSize);
        }

        IMFSample* sample = nullptr;
        if (SUCCEEDED(hr)) {
            hr = MFCreateSample(&sample);
        }
        if (SUCCEEDED(hr)) {
            sample->AddBuffer(buffer);
            sample->SetSampleTime(m_rtStart);
            sample->SetSampleDuration(m_frameDuration);
            hr = m_sinkWriter->WriteSample(m_streamIndex, sample);
            m_rtStart += m_frameDuration;
        }

        if (sample) sample->Release();
        if (buffer) buffer->Release();
        return SUCCEEDED(hr);
    }

    void close() {
        if (m_sinkWriter) {
            m_sinkWriter->Finalize();
            m_sinkWriter->Release();
            m_sinkWriter = nullptr;
        }
        if (m_mfStarted) {
            MFShutdown();
            m_mfStarted = false;
        }
        if (m_comInitialized) {
            CoUninitialize();
            m_comInitialized = false;
        }
    }

private:
    IMFSinkWriter* m_sinkWriter = nullptr;
    DWORD m_streamIndex = 0;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 24;
    LONGLONG m_frameDuration = 0;
    LONGLONG m_rtStart = 0;
    bool m_mfStarted = false;
    bool m_comInitialized = false;
};
#endif

} // namespace

struct VmVideoRecorder::Impl {
    enum class Backend { None, NativeMp4, NativeAvi, Ffmpeg };
    Backend backend = Backend::None;
#ifdef _WIN32
    MediaFoundationMp4Writer mfWriter;
#endif
    MjpegAviWriter aviWriter;
    std::unique_ptr<QProcess> ffmpegProc;
};

VmVideoRecorder::VmVideoRecorder(QObject* parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>()) {}

VmVideoRecorder::~VmVideoRecorder() {
    stop();
}

QString VmVideoRecorder::findFfmpegBinary() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("ffmpeg/ffmpeg.exe")),
        QDir(appDir).filePath(QStringLiteral("ffmpeg.exe")),
        QDir(appDir).filePath(QStringLiteral("qemu/ffmpeg.exe"))
    };
    for (const QString& p : candidates) {
        if (QFileInfo::exists(p) && QFileInfo(p).isFile()) {
            return QDir::toNativeSeparators(p);
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

bool VmVideoRecorder::start(const QString& outputPath,
                            VideoFormat format,
                            int width,
                            int height,
                            int fps,
                            QString* errorOut) {
    stop();

    // Ensure even dimensions for H.264/VP9/Theora encoders
    m_width = qMax(64, width & ~1);
    m_height = qMax(64, height & ~1);
    m_fps = qBound(5, fps, 60);
    m_format = format;
    m_outputPath = outputPath;
    m_framesWritten = 0;

    QDir().mkpath(QFileInfo(outputPath).absolutePath());

    // 1. Native Windows Media Foundation MP4 (default, zero external dependency)
    if (format == VideoFormat::Mp4) {
#ifdef _WIN32
        if (m_impl->mfWriter.open(outputPath, m_width, m_height, m_fps, errorOut)) {
            m_impl->backend = Impl::Backend::NativeMp4;
            m_recording = true;
            return true;
        }
#endif
    }

    // 2. Native Built-in Open-Source MJPEG AVI (zero external dependency)
    if (format == VideoFormat::Avi) {
        if (m_impl->aviWriter.open(outputPath, m_width, m_height, m_fps)) {
            m_impl->backend = Impl::Backend::NativeAvi;
            m_recording = true;
            return true;
        }
        if (errorOut) *errorOut = QStringLiteral("Gagal membuka file output AVI: %1").arg(outputPath);
        return false;
    }

    // 3. FFmpeg pipeline for Open-Source formats (WebM VP9, MKV, OGV Theora, or MP4 fallback)
    const QString ffmpeg = findFfmpegBinary();
    if (ffmpeg.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral(
                "Format %1 memerlukan ffmpeg.exe (tidak ditemukan di PATH maupun folder WaluhBox).\n\n"
                "Gunakan format bawaan MP4 (H.264) atau AVI (Motion JPEG Open-Source) yang berjalan "
                "secara native tanpa ffmpeg, atau letakkan ffmpeg.exe di sebelah WaluhBox.exe.")
                .arg(videoFormatDisplayName(format));
        }
        return false;
    }

    QStringList args;
    args << QStringLiteral("-y")
         << QStringLiteral("-f") << QStringLiteral("rawvideo")
         << QStringLiteral("-pix_fmt") << QStringLiteral("bgra")
         << QStringLiteral("-s") << QStringLiteral("%1x%2").arg(m_width).arg(m_height)
         << QStringLiteral("-r") << QString::number(m_fps)
         << QStringLiteral("-i") << QStringLiteral("pipe:0");

    switch (format) {
    case VideoFormat::Webm:
        args << QStringLiteral("-c:v") << QStringLiteral("libvpx-vp9")
             << QStringLiteral("-deadline") << QStringLiteral("realtime")
             << QStringLiteral("-cpu-used") << QStringLiteral("8")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        break;
    case VideoFormat::Mkv:
        args << QStringLiteral("-c:v") << QStringLiteral("libvpx")
             << QStringLiteral("-deadline") << QStringLiteral("realtime")
             << QStringLiteral("-cpu-used") << QStringLiteral("8")
             << QStringLiteral("-b:v") << QStringLiteral("2M")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        break;
    case VideoFormat::Ogv:
        args << QStringLiteral("-c:v") << QStringLiteral("libtheora")
             << QStringLiteral("-qscale:v") << QStringLiteral("7")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        break;
    case VideoFormat::Mp4:
    default:
        args << QStringLiteral("-c:v") << QStringLiteral("libx264")
             << QStringLiteral("-preset") << QStringLiteral("ultrafast")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p");
        break;
    }

    args << outputPath;

    m_impl->ffmpegProc = std::make_unique<QProcess>();
    m_impl->ffmpegProc->start(ffmpeg, args);
    if (!m_impl->ffmpegProc->waitForStarted(5000)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Gagal menjalankan ffmpeg: %1").arg(m_impl->ffmpegProc->errorString());
        }
        m_impl->ffmpegProc.reset();
        return false;
    }

    m_impl->backend = Impl::Backend::Ffmpeg;
    m_recording = true;
    return true;
}

bool VmVideoRecorder::writeFrame(const QImage& frame) {
    if (!m_recording || frame.isNull()) return false;

    QImage normalized = frame;
    if (normalized.width() != m_width || normalized.height() != m_height) {
        normalized = normalized.scaled(m_width, m_height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (normalized.format() != QImage::Format_RGB32 && normalized.format() != QImage::Format_ARGB32) {
        normalized = normalized.convertToFormat(QImage::Format_RGB32);
    }

    bool ok = false;
    switch (m_impl->backend) {
    case Impl::Backend::NativeMp4:
#ifdef _WIN32
        ok = m_impl->mfWriter.writeFrame(normalized);
#endif
        break;
    case Impl::Backend::NativeAvi:
        ok = m_impl->aviWriter.writeFrame(normalized);
        break;
    case Impl::Backend::Ffmpeg:
        if (m_impl->ffmpegProc && m_impl->ffmpegProc->state() == QProcess::Running) {
            const qint64 bytesPerLine = static_cast<qint64>(m_width) * 4;
            for (int y = 0; y < m_height; ++y) {
                m_impl->ffmpegProc->write(reinterpret_cast<const char*>(normalized.constScanLine(y)), bytesPerLine);
            }
            ok = true;
        }
        break;
    case Impl::Backend::None:
        break;
    }

    if (ok) {
        ++m_framesWritten;
    }
    return ok;
}

void VmVideoRecorder::stop() {
    if (!m_recording && m_impl->backend == Impl::Backend::None) {
        return;
    }

    switch (m_impl->backend) {
    case Impl::Backend::NativeMp4:
#ifdef _WIN32
        m_impl->mfWriter.close();
#endif
        break;
    case Impl::Backend::NativeAvi:
        m_impl->aviWriter.close();
        break;
    case Impl::Backend::Ffmpeg:
        if (m_impl->ffmpegProc) {
            m_impl->ffmpegProc->closeWriteChannel();
            if (!m_impl->ffmpegProc->waitForFinished(8000)) {
                m_impl->ffmpegProc->kill();
                m_impl->ffmpegProc->waitForFinished(2000);
            }
            m_impl->ffmpegProc.reset();
        }
        break;
    case Impl::Backend::None:
        break;
    }

    m_impl->backend = Impl::Backend::None;
    m_recording = false;
}

} // namespace qemubox
