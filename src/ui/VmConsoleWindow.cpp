#include "ui/VmConsoleWindow.h"

#include "core/VmInstance.h"

#include <QAction>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtEndian>
#include <cstring>

namespace qemubox {

namespace {

quint16 readU16BE(const char* p) {
    return qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(p));
}

quint32 readU32BE(const char* p) {
    return qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(p));
}

qint32 readS32BE(const char* p) {
    return static_cast<qint32>(readU32BE(p));
}

void appendU16BE(QByteArray& out, quint16 v) {
    uchar b[2];
    qToBigEndian(v, b);
    out.append(reinterpret_cast<const char*>(b), 2);
}

void appendU32BE(QByteArray& out, quint32 v) {
    uchar b[4];
    qToBigEndian(v, b);
    out.append(reinterpret_cast<const char*>(b), 4);
}

} // namespace

VncDisplayCanvas::VncDisplayCanvas(QWidget* parent)
    : QWidget(parent)
    , m_socket(new QTcpSocket(this))
    , m_retryTimer(new QTimer(this)) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(640, 400);
    setAttribute(Qt::WA_OpaquePaintEvent);

    m_retryTimer->setSingleShot(true);
    m_retryTimer->setInterval(400);

    connect(m_socket, &QTcpSocket::connected, this, &VncDisplayCanvas::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &VncDisplayCanvas::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &VncDisplayCanvas::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &VncDisplayCanvas::onSocketError);
    connect(m_retryTimer, &QTimer::timeout, this, &VncDisplayCanvas::onRetryTimer);
}

void VncDisplayCanvas::connectToVnc(const QString& host, quint16 port) {
    disconnectFromVnc();
    m_host = host;
    m_port = port;
    m_retriesLeft = 25;
    emit statusChanged(tr("Menghubungkan ke VNC %1:%2...").arg(host).arg(port));
    m_socket->connectToHost(m_host, m_port);
}

void VncDisplayCanvas::disconnectFromVnc() {
    m_retryTimer->stop();
    m_retriesLeft = 0;
    m_state = State::Disconnected;
    m_buf.clear();
    m_inFbUpdate = false;
    m_rectsRemaining = 0;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
}

void VncDisplayCanvas::onRetryTimer() {
    if (m_retriesLeft > 0) {
        --m_retriesLeft;
        m_socket->abort();
        m_socket->connectToHost(m_host, m_port);
    }
}

void VncDisplayCanvas::onConnected() {
    m_retryTimer->stop();
    m_retriesLeft = 0;
    m_buf.clear();
    m_inFbUpdate = false;
    m_rectsRemaining = 0;
    m_state = State::WaitProtocolVersion;
    emit statusChanged(tr("Terhubung ke VNC %1:%2 — Negosiasi RFB...").arg(m_host).arg(m_port));
}

void VncDisplayCanvas::onDisconnected() {
    m_state = State::Disconnected;
    emit statusChanged(tr("Koneksi VNC terputus."));
    update();
}

void VncDisplayCanvas::onSocketError(QAbstractSocket::SocketError err) {
    if (m_state == State::Disconnected && m_retriesLeft > 0 &&
        (err == QAbstractSocket::ConnectionRefusedError ||
         err == QAbstractSocket::RemoteHostClosedError)) {
        m_retryTimer->start();
        return;
    }
    emit statusChanged(tr("VNC Error: %1").arg(m_socket->errorString()));
}

void VncDisplayCanvas::onReadyRead() {
    m_buf.append(m_socket->readAll());
    processBuffer();
}

void VncDisplayCanvas::processBuffer() {
    while (!m_buf.isEmpty()) {
        if (m_state == State::WaitProtocolVersion) {
            if (m_buf.size() < 12) return;
            m_buf.remove(0, 12);
            m_socket->write("RFB 003.008\n", 12);
            m_socket->flush();
            m_state = State::WaitSecurityTypes;
            continue;
        }

        if (m_state == State::WaitSecurityTypes) {
            if (m_buf.size() < 1) return;
            const int count = static_cast<quint8>(m_buf.at(0));
            if (count == 0) {
                emit statusChanged(tr("VNC server menolak koneksi."));
                disconnectFromVnc();
                return;
            }
            if (m_buf.size() < 1 + count) return;
            m_buf.remove(0, 1 + count);
            // Select SecurityType 1 (None)
            const char secNone = 0x01;
            m_socket->write(&secNone, 1);
            m_socket->flush();
            m_state = State::WaitSecurityResult;
            continue;
        }

        if (m_state == State::WaitSecurityResult) {
            if (m_buf.size() < 4) return;
            const quint32 res = readU32BE(m_buf.constData());
            m_buf.remove(0, 4);
            if (res != 0) {
                emit statusChanged(tr("Autentikasi VNC gagal."));
                disconnectFromVnc();
                return;
            }
            // ClientInit: shared = 1
            const char shared = 0x01;
            m_socket->write(&shared, 1);
            m_socket->flush();
            m_state = State::WaitServerInit;
            continue;
        }

        if (m_state == State::WaitServerInit) {
            if (m_buf.size() < 24) return;
            const quint32 nameLen = readU32BE(m_buf.constData() + 20);
            if (m_buf.size() < static_cast<qsizetype>(24 + nameLen)) return;

            m_fbWidth = readU16BE(m_buf.constData());
            m_fbHeight = readU16BE(m_buf.constData() + 2);
            m_buf.remove(0, static_cast<qsizetype>(24 + nameLen));

            m_framebuffer = QImage(m_fbWidth, m_fbHeight, QImage::Format_RGB32);
            m_framebuffer.fill(Qt::black);

            m_state = State::Normal;
            emit resolutionChanged(m_fbWidth, m_fbHeight);
            emit statusChanged(tr("VM Console Aktif (%1x%2)").arg(m_fbWidth).arg(m_fbHeight));

            sendSetPixelFormatAndEncodings();
            sendFramebufferUpdateRequest(false);
            update();
            continue;
        }

        // State::Normal
        if (!m_inFbUpdate) {
            const quint8 msgType = static_cast<quint8>(m_buf.at(0));
            if (msgType == 0) { // FramebufferUpdate
                if (m_buf.size() < 4) return;
                m_rectsRemaining = readU16BE(m_buf.constData() + 2);
                m_buf.remove(0, 4);
                m_inFbUpdate = true;
                if (m_rectsRemaining == 0) {
                    m_inFbUpdate = false;
                    sendFramebufferUpdateRequest(true);
                }
                continue;
            } else if (msgType == 1) { // SetColourMapEntries
                if (m_buf.size() < 6) return;
                const quint16 numColors = readU16BE(m_buf.constData() + 4);
                const qsizetype need = 6 + static_cast<qsizetype>(numColors) * 6;
                if (m_buf.size() < need) return;
                m_buf.remove(0, need);
                continue;
            } else if (msgType == 2) { // Bell
                m_buf.remove(0, 1);
                continue;
            } else if (msgType == 3) { // ServerCutText
                if (m_buf.size() < 8) return;
                const quint32 len = readU32BE(m_buf.constData() + 4);
                if (m_buf.size() < static_cast<qsizetype>(8 + len)) return;
                m_buf.remove(0, static_cast<qsizetype>(8 + len));
                continue;
            } else {
                // Unknown message type — resync safely
                m_buf.clear();
                return;
            }
        }

        // Parsing rectangles inside FramebufferUpdate
        while (m_inFbUpdate && m_rectsRemaining > 0) {
            if (m_buf.size() < 12) return;
            const quint16 x = readU16BE(m_buf.constData());
            const quint16 y = readU16BE(m_buf.constData() + 2);
            const quint16 w = readU16BE(m_buf.constData() + 4);
            const quint16 h = readU16BE(m_buf.constData() + 6);
            const qint32 encoding = readS32BE(m_buf.constData() + 8);

            if (encoding == -223) { // DesktopSize pseudo-encoding
                m_buf.remove(0, 12);
                m_fbWidth = w;
                m_fbHeight = h;
                m_framebuffer = QImage(m_fbWidth, m_fbHeight, QImage::Format_RGB32);
                m_framebuffer.fill(Qt::black);
                emit resolutionChanged(m_fbWidth, m_fbHeight);
                emit statusChanged(tr("VM Console Aktif (%1x%2)").arg(m_fbWidth).arg(m_fbHeight));
                --m_rectsRemaining;
                continue;
            }

            if (encoding == 0) { // Raw encoding (4 bytes per pixel RGB32)
                const qsizetype pixelBytes = static_cast<qsizetype>(w) * static_cast<qsizetype>(h) * 4;
                if (m_buf.size() < 12 + pixelBytes) return;

                const char* src = m_buf.constData() + 12;
                for (int row = 0; row < h; ++row) {
                    const int dstY = y + row;
                    if (dstY >= 0 && dstY < m_framebuffer.height() && x < m_framebuffer.width()) {
                        const int copyW = qMin<int>(w, m_framebuffer.width() - x);
                        uchar* dst = m_framebuffer.scanLine(dstY) + static_cast<qsizetype>(x) * 4;
                        std::memcpy(dst, src + static_cast<qsizetype>(row) * w * 4, static_cast<size_t>(copyW) * 4);
                    }
                }
                m_buf.remove(0, 12 + pixelBytes);
                --m_rectsRemaining;
                continue;
            }

            // Unsupported encoding
            m_buf.clear();
            m_inFbUpdate = false;
            m_rectsRemaining = 0;
            return;
        }

        if (m_inFbUpdate && m_rectsRemaining == 0) {
            m_inFbUpdate = false;
            update();
            sendFramebufferUpdateRequest(true);
        }
    }
}

void VncDisplayCanvas::sendSetPixelFormatAndEncodings() {
    // SetPixelFormat: 32-bit little-endian BGRX (matches QImage::Format_RGB32)
    QByteArray pf;
    pf.append(static_cast<char>(0)); // msg type
    pf.append(3, '\0');              // padding
    pf.append(static_cast<char>(32)); // bpp
    pf.append(static_cast<char>(24)); // depth
    pf.append(static_cast<char>(0));  // big-endian = 0
    pf.append(static_cast<char>(1));  // true-color = 1
    appendU16BE(pf, 255);             // red-max
    appendU16BE(pf, 255);             // green-max
    appendU16BE(pf, 255);             // blue-max
    pf.append(static_cast<char>(16)); // red-shift
    pf.append(static_cast<char>(8));  // green-shift
    pf.append(static_cast<char>(0));  // blue-shift
    pf.append(3, '\0');               // padding
    m_socket->write(pf);

    // SetEncodings: Raw (0) + DesktopSize (-223)
    QByteArray enc;
    enc.append(static_cast<char>(2)); // msg type
    enc.append(static_cast<char>(0)); // padding
    appendU16BE(enc, 2);              // count
    appendU32BE(enc, 0);              // Raw
    appendU32BE(enc, static_cast<quint32>(-223)); // DesktopSize
    m_socket->write(enc);
    m_socket->flush();
}

void VncDisplayCanvas::sendFramebufferUpdateRequest(bool incremental) {
    if (m_state != State::Normal || m_fbWidth <= 0 || m_fbHeight <= 0) return;
    QByteArray req;
    req.append(static_cast<char>(3));
    req.append(static_cast<char>(incremental ? 1 : 0));
    appendU16BE(req, 0);
    appendU16BE(req, 0);
    appendU16BE(req, static_cast<quint16>(m_fbWidth));
    appendU16BE(req, static_cast<quint16>(m_fbHeight));
    m_socket->write(req);
    m_socket->flush();
}

QRect VncDisplayCanvas::targetDrawRect() const {
    if (m_fbWidth <= 0 || m_fbHeight <= 0) return rect();
    const QSize scaled = QSize(m_fbWidth, m_fbHeight).scaled(size(), Qt::KeepAspectRatio);
    const int ox = (width() - scaled.width()) / 2;
    const int oy = (height() - scaled.height()) / 2;
    return QRect(ox, oy, scaled.width(), scaled.height());
}

void VncDisplayCanvas::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x0b, 0x11, 0x20));

    if (!m_framebuffer.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(targetDrawRect(), m_framebuffer);
    } else {
        p.setPen(QColor(0x94, 0xa3, 0xb8));
        p.drawText(rect(), Qt::AlignCenter, tr("Menghubungkan ke tampilan Virtual Machine..."));
    }
}

void VncDisplayCanvas::sendPointerEvent(const QPointF& widgetPos, Qt::MouseButtons buttons, int wheelMask) {
    if (m_state != State::Normal || m_fbWidth <= 0 || m_fbHeight <= 0) return;
    const QRect dst = targetDrawRect();
    if (dst.width() <= 0 || dst.height() <= 0) return;

    const double rx = (widgetPos.x() - dst.x()) / static_cast<double>(dst.width());
    const double ry = (widgetPos.y() - dst.y()) / static_cast<double>(dst.height());
    const int fx = qBound(0, static_cast<int>(rx * m_fbWidth), m_fbWidth - 1);
    const int fy = qBound(0, static_cast<int>(ry * m_fbHeight), m_fbHeight - 1);

    quint8 mask = static_cast<quint8>(wheelMask);
    if (buttons & Qt::LeftButton)   mask |= 0x01;
    if (buttons & Qt::MiddleButton) mask |= 0x02;
    if (buttons & Qt::RightButton)  mask |= 0x04;

    QByteArray msg;
    msg.append(static_cast<char>(5));
    msg.append(static_cast<char>(mask));
    appendU16BE(msg, static_cast<quint16>(fx));
    appendU16BE(msg, static_cast<quint16>(fy));
    m_socket->write(msg);
    m_socket->flush();
}

void VncDisplayCanvas::mouseMoveEvent(QMouseEvent* event) {
    sendPointerEvent(event->position(), event->buttons());
}

void VncDisplayCanvas::mousePressEvent(QMouseEvent* event) {
    setFocus();
    sendPointerEvent(event->position(), event->buttons());
}

void VncDisplayCanvas::mouseReleaseEvent(QMouseEvent* event) {
    sendPointerEvent(event->position(), event->buttons());
}

void VncDisplayCanvas::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) return;
    const int wheelBit = (delta > 0) ? 0x08 : 0x10;
    sendPointerEvent(event->position(), event->buttons(), wheelBit);
    sendPointerEvent(event->position(), event->buttons(), 0);
}

void VncDisplayCanvas::sendKeyEvent(quint32 keysym, bool down) {
    if (m_state != State::Normal || keysym == 0) return;
    QByteArray msg;
    msg.append(static_cast<char>(4));
    msg.append(static_cast<char>(down ? 1 : 0));
    msg.append(2, '\0');
    appendU32BE(msg, keysym);
    m_socket->write(msg);
    m_socket->flush();
}

void VncDisplayCanvas::sendCtrlAltDel() {
    sendKeyEvent(0xffe3, true);  // Control_L
    sendKeyEvent(0xffe9, true);  // Alt_L
    sendKeyEvent(0xffff, true);  // Delete
    sendKeyEvent(0xffff, false);
    sendKeyEvent(0xffe9, false);
    sendKeyEvent(0xffe3, false);
}

quint32 VncDisplayCanvas::qtKeyToX11Keysym(int key, const QString& text) {
    switch (key) {
    case Qt::Key_Backspace: return 0xff08;
    case Qt::Key_Tab:       return 0xff09;
    case Qt::Key_Return:
    case Qt::Key_Enter:     return 0xff0d;
    case Qt::Key_Escape:    return 0xff1b;
    case Qt::Key_Insert:    return 0xff63;
    case Qt::Key_Delete:    return 0xffff;
    case Qt::Key_Home:      return 0xff50;
    case Qt::Key_Left:      return 0xff51;
    case Qt::Key_Up:        return 0xff52;
    case Qt::Key_Right:     return 0xff53;
    case Qt::Key_Down:      return 0xff54;
    case Qt::Key_PageUp:    return 0xff55;
    case Qt::Key_PageDown:  return 0xff56;
    case Qt::Key_End:       return 0xff57;
    case Qt::Key_Shift:     return 0xffe1;
    case Qt::Key_Control:   return 0xffe3;
    case Qt::Key_Meta:      return 0xffe7;
    case Qt::Key_Alt:       return 0xffe9;
    case Qt::Key_CapsLock:  return 0xffe5;
    case Qt::Key_F1:        return 0xffbe;
    case Qt::Key_F2:        return 0xffbf;
    case Qt::Key_F3:        return 0xffc0;
    case Qt::Key_F4:        return 0xffc1;
    case Qt::Key_F5:        return 0xffc2;
    case Qt::Key_F6:        return 0xffc3;
    case Qt::Key_F7:        return 0xffc4;
    case Qt::Key_F8:        return 0xffc5;
    case Qt::Key_F9:        return 0xffc6;
    case Qt::Key_F10:       return 0xffc7;
    case Qt::Key_F11:       return 0xffc8;
    case Qt::Key_F12:       return 0xffc9;
    default: break;
    }

    if (!text.isEmpty()) {
        const ushort ch = text.at(0).unicode();
        if (ch >= 0x20 && ch <= 0x7e) {
            return ch;
        }
    }
    if (key >= 0x20 && key <= 0x7e) {
        return static_cast<quint32>(key);
    }
    return 0;
}

void VncDisplayCanvas::keyPressEvent(QKeyEvent* event) {
    const quint32 sym = qtKeyToX11Keysym(event->key(), event->text());
    if (sym != 0) {
        sendKeyEvent(sym, true);
    }
    event->accept();
}

void VncDisplayCanvas::keyReleaseEvent(QKeyEvent* event) {
    const quint32 sym = qtKeyToX11Keysym(event->key(), event->text());
    if (sym != 0) {
        sendKeyEvent(sym, false);
    }
    event->accept();
}

// ============================================================================
// VmConsoleWindow
// ============================================================================

VmConsoleWindow::VmConsoleWindow(VmInstance* vm, QWidget* parent)
    : QMainWindow(parent)
    , m_vm(vm)
    , m_canvas(new VncDisplayCanvas(this))
    , m_recorder(new VmVideoRecorder(this))
    , m_recordTimer(new QTimer(this)) {
    setWindowTitle(tr("%1 [Running] — WaluhBox VM Console").arg(vm->config().name));
    resize(1024, 720);
    setCentralWidget(m_canvas);

    auto* toolbar = addToolBar(tr("VM Console Controls"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto* actCad = toolbar->addAction(tr("Ctrl+Alt+Del"));
    toolbar->addSeparator();
    auto* actPause = toolbar->addAction(style()->standardIcon(QStyle::SP_MediaPause), tr("Pause"));
    auto* actResume = toolbar->addAction(style()->standardIcon(QStyle::SP_MediaPlay), tr("Resume"));
    auto* actReset = toolbar->addAction(style()->standardIcon(QStyle::SP_BrowserReload), tr("Reset"));
    auto* actShutdown = toolbar->addAction(style()->standardIcon(QStyle::SP_DialogCloseButton), tr("ACPI Shutdown"));
    toolbar->addSeparator();

    // Screenshot button with dropdown (Quick PNG + Save As...)
    auto* screenshotBtn = new QToolButton(toolbar);
    screenshotBtn->setIcon(style()->standardIcon(QStyle::SP_DialogSaveButton));
    screenshotBtn->setText(tr("Screenshot"));
    screenshotBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    screenshotBtn->setPopupMode(QToolButton::MenuButtonPopup);
    screenshotBtn->setToolTip(tr("Ambil tangkapan layar VM (PNG/JPG/BMP)"));

    auto* ssMenu = new QMenu(screenshotBtn);
    ssMenu->addAction(tr("Quick Screenshot (Auto-save PNG)"), this, &VmConsoleWindow::onTakeScreenshot);
    ssMenu->addAction(tr("Save Screenshot As... (PNG / JPG / BMP)"), this, &VmConsoleWindow::onTakeScreenshotAs);
    screenshotBtn->setMenu(ssMenu);
    connect(screenshotBtn, &QToolButton::clicked, this, &VmConsoleWindow::onTakeScreenshot);
    toolbar->addWidget(screenshotBtn);

    // VMware Workstation 6-style Record Video toggle button
    m_actRecord = toolbar->addAction(style()->standardIcon(QStyle::SP_DriveDVDIcon), tr("Record Video"));
    m_actRecord->setToolTip(tr("Rekam video layar VM (MP4 default atau format open-source: AVI/WebM/MKV/OGV)"));

    toolbar->addSeparator();
    auto* actNetwork = toolbar->addAction(style()->standardIcon(QStyle::SP_DriveNetIcon), tr("Network"));
    actNetwork->setToolTip(tr("Ubah, tambah, atau putus/sambung adapter jaringan secara LIVE melalui QMP"));
    auto* actReconnect = toolbar->addAction(tr("Reconnect Display"));

    connect(actCad, &QAction::triggered, m_canvas, &VncDisplayCanvas::sendCtrlAltDel);
    connect(actPause, &QAction::triggered, m_vm, &VmInstance::pause);
    connect(actResume, &QAction::triggered, m_vm, &VmInstance::resume);
    connect(actReset, &QAction::triggered, m_vm, &VmInstance::reset);
    connect(actShutdown, &QAction::triggered, m_vm, &VmInstance::acpiShutdown);
    connect(m_actRecord, &QAction::triggered, this, &VmConsoleWindow::onToggleRecordVideo);
    connect(actNetwork, &QAction::triggered, this, &VmConsoleWindow::networkSettingsRequested);
    connect(actReconnect, &QAction::triggered, this, &VmConsoleWindow::reconnect);
    connect(m_recordTimer, &QTimer::timeout, this, &VmConsoleWindow::onRecordFrameTick);

    m_statusLabel = new QLabel(tr("Menghubungkan..."), this);
    m_recBadgeLabel = new QLabel(this);
    m_recBadgeLabel->setVisible(false);
    m_recBadgeLabel->setStyleSheet(QStringLiteral(
        "color: #ffffff; background: #dc2626; font-weight: 700; "
        "border-radius: 4px; padding: 2px 8px; margin-right: 6px;"));

    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_recBadgeLabel);

    connect(m_canvas, &VncDisplayCanvas::statusChanged, m_statusLabel, &QLabel::setText);
    connect(m_vm, &VmInstance::stateChanged, this, [this](const QString&, VmState st) {
        if (st == VmState::PoweredOff || st == VmState::Error) {
            if (m_recorder->isRecording()) {
                stopRecording(true);
            }
            m_canvas->disconnectFromVnc();
            m_statusLabel->setText(tr("VM dimatikan."));
        }
    });

    reconnect();
}

VmConsoleWindow::~VmConsoleWindow() {
    if (m_recorder->isRecording()) {
        stopRecording(false);
    }
    m_canvas->disconnectFromVnc();
}

void VmConsoleWindow::reconnect() {
    m_canvas->connectToVnc(QStringLiteral("127.0.0.1"), 5900);
}

void VmConsoleWindow::onTakeScreenshot() {
    const QImage frame = m_canvas->currentFrame();
    if (frame.isNull()) {
        QMessageBox::warning(this, tr("Screenshot"), tr("Belum ada frame tampilan VM yang tersedia untuk diambil."));
        return;
    }

    const QString picBase = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString dirPath = QDir(picBase).filePath(QStringLiteral("WaluhBox Screenshots"));
    QDir().mkpath(dirPath);

    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString filePath = QDir::toNativeSeparators(
        QDir(dirPath).filePath(QStringLiteral("%1_%2.png").arg(m_vm->config().name, ts)));

    if (frame.save(filePath, "PNG")) {
        m_statusLabel->setText(tr("Screenshot disimpan: %1").arg(filePath));
    } else {
        QMessageBox::critical(this, tr("Screenshot Gagal"), tr("Gagal menyimpan gambar ke: %1").arg(filePath));
    }
}

void VmConsoleWindow::onTakeScreenshotAs() {
    const QImage frame = m_canvas->currentFrame();
    if (frame.isNull()) {
        QMessageBox::warning(this, tr("Screenshot"), tr("Belum ada frame tampilan VM yang tersedia untuk diambil."));
        return;
    }

    const QString picBase = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString dirPath = QDir(picBase).filePath(QStringLiteral("WaluhBox Screenshots"));
    QDir().mkpath(dirPath);

    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString defaultFile = QDir(dirPath).filePath(QStringLiteral("%1_%2.png").arg(m_vm->config().name, ts));

    const QString chosen = QFileDialog::getSaveFileName(
        this,
        tr("Save VM Screenshot"),
        defaultFile,
        tr("PNG Image (*.png);;JPEG Image (*.jpg *.jpeg);;BMP Image (*.bmp)"));
    if (chosen.isEmpty()) return;

    if (frame.save(chosen)) {
        m_statusLabel->setText(tr("Screenshot disimpan: %1").arg(QDir::toNativeSeparators(chosen)));
    } else {
        QMessageBox::critical(this, tr("Screenshot Gagal"), tr("Gagal menyimpan gambar ke: %1").arg(chosen));
    }
}

void VmConsoleWindow::onToggleRecordVideo() {
    if (m_recorder->isRecording()) {
        stopRecording(true);
        return;
    }

    const QImage frame = m_canvas->currentFrame();
    if (frame.isNull()) {
        QMessageBox::warning(this, tr("Record Video"), tr("Tunggu hingga tampilan VM muncul sebelum mulai merekam."));
        return;
    }

    // VMware Workstation 6-style Capture Movie setup dialog
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Capture Movie — Rekam Video VM"));
    dlg.setMinimumWidth(520);

    auto* layout = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout();

    auto* formatCombo = new QComboBox(&dlg);
    formatCombo->addItem(videoFormatDisplayName(VideoFormat::Mp4), static_cast<int>(VideoFormat::Mp4));
    formatCombo->addItem(videoFormatDisplayName(VideoFormat::Avi), static_cast<int>(VideoFormat::Avi));
    formatCombo->addItem(videoFormatDisplayName(VideoFormat::Webm), static_cast<int>(VideoFormat::Webm));
    formatCombo->addItem(videoFormatDisplayName(VideoFormat::Mkv), static_cast<int>(VideoFormat::Mkv));
    formatCombo->addItem(videoFormatDisplayName(VideoFormat::Ogv), static_cast<int>(VideoFormat::Ogv));
    formatCombo->setCurrentIndex(0); // Default: .mp4

    auto* fpsCombo = new QComboBox(&dlg);
    fpsCombo->addItem(tr("15 FPS (Hemat Ukuran)"), 15);
    fpsCombo->addItem(tr("24 FPS (Standar — Direkomendasikan)"), 24);
    fpsCombo->addItem(tr("30 FPS (Halus)"), 30);
    fpsCombo->setCurrentIndex(1);

    const QString vidBase = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString recDir = QDir(vidBase).filePath(QStringLiteral("WaluhBox Recordings"));
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString baseName = QStringLiteral("%1_%2").arg(m_vm->config().name, ts);

    auto* pathRow = new QHBoxLayout();
    auto* pathEdit = new QLineEdit(
        QDir::toNativeSeparators(QDir(recDir).filePath(baseName + QStringLiteral(".mp4"))), &dlg);
    auto* browseBtn = new QPushButton(tr("Browse..."), &dlg);
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn);

    auto* noteLabel = new QLabel(&dlg);
    noteLabel->setWordWrap(true);
    noteLabel->setStyleSheet(QStringLiteral("color: #475569; font-size: 8.5pt;"));
    const bool hasFfmpeg = !VmVideoRecorder::findFfmpegBinary().isEmpty();
    noteLabel->setText(hasFfmpeg
        ? tr("Format MP4 (native Windows), AVI (built-in open-source), serta WebM/MKV/OGV (FFmpeg) siap digunakan.")
        : tr("Format MP4 (H.264 native Windows) dan AVI (Motion JPEG open-source) siap langsung tanpa FFmpeg. "
             "Untuk WebM/MKV/OGV, pasang ffmpeg.exe di PATH atau folder WaluhBox."));

    // Auto-update file extension when format changes
    connect(formatCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [formatCombo, pathEdit]() {
        const auto fmt = static_cast<VideoFormat>(formatCombo->currentData().toInt());
        const QString ext = videoFormatExtension(fmt);
        QFileInfo fi(pathEdit->text());
        const QString updated = QDir(fi.absolutePath()).filePath(fi.completeBaseName() + QLatin1Char('.') + ext);
        pathEdit->setText(QDir::toNativeSeparators(updated));
    });

    connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, formatCombo, pathEdit]() {
        const auto fmt = static_cast<VideoFormat>(formatCombo->currentData().toInt());
        const QString ext = videoFormatExtension(fmt);
        const QString filter = QStringLiteral("Video File (*.%1);;All Files (*.*)").arg(ext);
        const QString chosen = QFileDialog::getSaveFileName(&dlg, tr("Simpan Rekaman Video"), pathEdit->text(), filter);
        if (!chosen.isEmpty()) {
            pathEdit->setText(QDir::toNativeSeparators(chosen));
        }
    });

    form->addRow(tr("Format Video:"), formatCombo);
    form->addRow(tr("Frame Rate:"), fpsCombo);
    form->addRow(tr("File Output:"), pathRow);
    layout->addLayout(form);
    layout->addWidget(noteLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
    auto* startBtn = buttons->addButton(tr("Mulai Rekam"), QDialogButtonBox::AcceptRole);
    startBtn->setObjectName(QStringLiteral("dangerBtn"));
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() != QDialog::Accepted) return;

    const auto fmt = static_cast<VideoFormat>(formatCombo->currentData().toInt());
    const int fps = fpsCombo->currentData().toInt();
    const QString outPath = pathEdit->text().trimmed();

    QString err;
    if (!m_recorder->start(outPath, fmt, frame.width(), frame.height(), fps, &err)) {
        QMessageBox::critical(this, tr("Gagal Memulai Rekaman"), err);
        return;
    }

    m_recordElapsed.start();
    m_recordTimer->start(qMax(15, 1000 / fps));
    m_actRecord->setText(tr("Stop Recording"));
    m_actRecord->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    m_recBadgeLabel->setText(tr("● REC 00:00"));
    m_recBadgeLabel->setVisible(true);
    m_statusLabel->setText(tr("Merekam video ke: %1").arg(outPath));
}

void VmConsoleWindow::onRecordFrameTick() {
    if (!m_recorder->isRecording()) return;
    const QImage frame = m_canvas->currentFrame();
    if (!frame.isNull()) {
        m_recorder->writeFrame(frame);
    }

    const qint64 secs = m_recordElapsed.elapsed() / 1000;
    const qint64 mins = secs / 60;
    const qint64 rem = secs % 60;
    m_recBadgeLabel->setText(
        QStringLiteral("● REC %1:%2 (%3 frames)")
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(rem, 2, 10, QLatin1Char('0'))
            .arg(m_recorder->framesWritten()));
}

void VmConsoleWindow::stopRecording(bool notifyUser) {
    m_recordTimer->stop();
    const QString savedPath = m_recorder->outputPath();
    const qint64 frames = m_recorder->framesWritten();
    m_recorder->stop();

    m_actRecord->setText(tr("Record Video"));
    m_actRecord->setIcon(style()->standardIcon(QStyle::SP_DriveDVDIcon));
    m_recBadgeLabel->setVisible(false);

    if (notifyUser && !savedPath.isEmpty()) {
        m_statusLabel->setText(tr("Rekaman selesai (%1 frame): %2").arg(frames).arg(savedPath));
        QMessageBox::information(
            this,
            tr("Rekaman Video Disimpan"),
            tr("Video berhasil direkam (%1 frame) dan disimpan ke:\n%2").arg(frames).arg(savedPath));
    }
}

} // namespace qemubox
