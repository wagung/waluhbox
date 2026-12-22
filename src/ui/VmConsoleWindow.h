#pragma once

#include "core/VmVideoRecorder.h"

#include <QElapsedTimer>
#include <QImage>
#include <QMainWindow>
#include <QTcpSocket>
#include <QTimer>

class QAction;
class QLabel;

namespace qemubox {

class VmInstance;

class VncDisplayCanvas : public QWidget {
    Q_OBJECT

public:
    explicit VncDisplayCanvas(QWidget* parent = nullptr);

    void connectToVnc(const QString& host, quint16 port);
    void disconnectFromVnc();
    void sendCtrlAltDel();
    QImage currentFrame() const { return m_framebuffer; }

signals:
    void statusChanged(const QString& text);
    void resolutionChanged(int width, int height);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError err);
    void onRetryTimer();

private:
    enum class State {
        Disconnected,
        WaitProtocolVersion,
        WaitSecurityTypes,
        WaitSecurityResult,
        WaitServerInit,
        Normal
    };

    void processBuffer();
    void sendSetPixelFormatAndEncodings();
    void sendFramebufferUpdateRequest(bool incremental);
    void sendPointerEvent(const QPointF& widgetPos, Qt::MouseButtons buttons, int wheelMask = 0);
    void sendKeyEvent(quint32 keysym, bool down);
    static quint32 qtKeyToX11Keysym(int key, const QString& text);

    QRect targetDrawRect() const;

    QTcpSocket* m_socket = nullptr;
    QTimer* m_retryTimer = nullptr;
    QString m_host;
    quint16 m_port = 5900;
    int m_retriesLeft = 0;

    State m_state = State::Disconnected;
    QByteArray m_buf;
    QImage m_framebuffer;
    int m_fbWidth = 0;
    int m_fbHeight = 0;

    // Incremental RFB FramebufferUpdate parser state
    bool m_inFbUpdate = false;
    int m_rectsRemaining = 0;
};

class VmConsoleWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit VmConsoleWindow(VmInstance* vm, QWidget* parent = nullptr);
    ~VmConsoleWindow() override;

    void reconnect();

signals:
    void networkSettingsRequested();

private slots:
    void onTakeScreenshot();
    void onTakeScreenshotAs();
    void onToggleRecordVideo();
    void onRecordFrameTick();

private:
    void stopRecording(bool notifyUser);

    VmInstance* m_vm = nullptr;
    VncDisplayCanvas* m_canvas = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_recBadgeLabel = nullptr;
    QAction* m_actRecord = nullptr;

    VmVideoRecorder* m_recorder = nullptr;
    QTimer* m_recordTimer = nullptr;
    QElapsedTimer m_recordElapsed;
};

} // namespace qemubox
