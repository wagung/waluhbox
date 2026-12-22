#include "core/VmInstance.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHostAddress>
#include <QImage>
#include <QTcpServer>

namespace qemubox {

VmInstance::VmInstance(const VmConfig& config, QObject* parent)
    : QObject(parent)
    , m_config(config)
    , m_process(new QProcess(this))
    , m_qmp(new QmpClient(this))
    , m_previewTimer(new QTimer(this)) {
    m_previewTempFile = QDir::toNativeSeparators(
        QDir::temp().filePath(QStringLiteral("waluhbox_preview_%1.png").arg(m_config.id)));
    m_previewTimer->setInterval(m_previewIntervalMs);
    connect(m_previewTimer, &QTimer::timeout, this, &VmInstance::onPreviewTimerTick);

    connect(m_process, &QProcess::started, this, &VmInstance::onProcessStarted);
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &VmInstance::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &VmInstance::onProcessError);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &VmInstance::onStdoutReady);
    connect(m_process, &QProcess::readyReadStandardError, this, &VmInstance::onStderrReady);

    connect(m_qmp, &QmpClient::ready, this, &VmInstance::onQmpReady);
    connect(m_qmp, &QmpClient::eventReceived, this, &VmInstance::onQmpEvent);
    connect(m_qmp, &QmpClient::vmStatusUpdated, this, &VmInstance::onQmpStatusUpdated);
    connect(m_qmp, &QmpClient::responseReceived, this, &VmInstance::onQmpResponse);
    connect(m_qmp, &QmpClient::errorOccurred, this, &VmInstance::onQmpError);
    connect(m_qmp, &QmpClient::rawTraffic, this, [this](const QString& dir, const QString& json) {
        const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
        const QString formatted = QStringLiteral("[%1] %2 -> %3").arg(ts, dir, json);
        m_qmpHistory.append(formatted);
        if (m_qmpHistory.size() > 2000) {
            m_qmpHistory.removeFirst();
        }
        emit qmpTraffic(m_config.id, dir, json);
    });
}

VmInstance::~VmInstance() {
    m_previewTimer->stop();
    QFile::remove(m_previewTempFile);
    if (m_process->state() != QProcess::NotRunning) {
        m_qmp->disconnectFromHost();
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

void VmInstance::setPreviewIntervalMs(int intervalMs) {
    m_previewIntervalMs = intervalMs;
    if (m_previewIntervalMs <= 0) {
        m_previewTimer->stop();
    } else {
        m_previewTimer->setInterval(m_previewIntervalMs);
        if (m_qmp->isReady() && (m_state == VmState::Running || m_state == VmState::Paused)) {
            m_previewTimer->start();
        }
    }
}

void VmInstance::requestPreviewNow() {
    if (!m_qmp->isReady() || m_pendingScreendumpId >= 0) {
        return;
    }
    m_pendingScreendumpId = m_qmp->screendump(m_previewTempFile, QStringLiteral("png"), true);
}

void VmInstance::setConfig(const VmConfig& config) {
    m_config = config;
}

int VmInstance::allocateEphemeralPort() {
    QTcpServer server;
    if (server.listen(QHostAddress::LocalHost, 0)) {
        return static_cast<int>(server.serverPort());
    }
    return 4444;
}

bool VmInstance::start(const QString& qemuBinaryPath, QString* errorOut) {
    if (m_process->state() != QProcess::NotRunning) {
        if (errorOut) *errorOut = QStringLiteral("VM sudah berjalan.");
        return false;
    }

    if (!QFileInfo::exists(qemuBinaryPath)) {
        const QString msg = QStringLiteral("Binary QEMU tidak ditemukan di: %1\nAtur path QEMU melalui menu File -> Preferences.")
                                .arg(qemuBinaryPath);
        if (errorOut) *errorOut = msg;
        appendLog(QStringLiteral("[ERROR] ") + msg);
        setState(VmState::Error);
        return false;
    }

    m_activeQmpPort = (m_config.qmpPort > 0) ? m_config.qmpPort : allocateEphemeralPort();
    const QStringList args = m_config.buildQemuArguments(m_activeQmpPort);

    appendLog(QStringLiteral("[LAUNCH] %1 %2").arg(qemuBinaryPath, args.join(QLatin1Char(' '))));
    setState(VmState::Starting);

    m_process->start(qemuBinaryPath, args);
    if (!m_process->waitForStarted(5000)) {
        const QString msg = QStringLiteral("Gagal memulai proses QEMU: %1").arg(m_process->errorString());
        if (errorOut) *errorOut = msg;
        appendLog(QStringLiteral("[ERROR] ") + msg);
        setState(VmState::Error);
        return false;
    }

    return true;
}

void VmInstance::pause() {
    if (m_qmp->isReady()) {
        m_qmp->pauseVm();
    }
}

void VmInstance::resume() {
    if (m_qmp->isReady()) {
        m_qmp->resumeVm();
    }
}

void VmInstance::reset() {
    if (m_qmp->isReady()) {
        m_qmp->resetVm();
    }
}

void VmInstance::acpiShutdown() {
    if (m_qmp->isReady()) {
        setState(VmState::Stopping);
        m_qmp->acpiShutdown();
    }
}

void VmInstance::forcePowerOff() {
    setState(VmState::Stopping);
    if (m_qmp->isReady()) {
        m_qmp->quitVm();
    } else if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }
}

bool VmInstance::applyLiveNetworkChanges(const QList<NetworkAdapterConfig>& newAdapters, QString* errorOut) {
    if (!m_qmp->isReady()) {
        if (errorOut) {
            *errorOut = QStringLiteral("QMP belum terhubung; perubahan jaringan live tidak dapat dikirim.");
        }
        return false;
    }

    auto isActive = [](const NetworkAdapterConfig& n) {
        if (!n.enabled || n.mode == QStringLiteral("none")) return false;
        if (n.mode == QStringLiteral("bridged") && n.bridgeInterface.trimmed().isEmpty()) return false;
        return true;
    };

    QHash<QString, NetworkAdapterConfig> oldMap;
    for (const auto& n : m_config.networkAdapters) {
        oldMap.insert(n.id, n);
    }

    QHash<QString, NetworkAdapterConfig> newMap;
    for (const auto& n : newAdapters) {
        newMap.insert(n.id, n);
    }

    // 1. Hot-remove adapters that were removed, disabled, or had driver/mode/mac/port changed
    for (const auto& oldNic : m_config.networkAdapters) {
        if (!isActive(oldNic)) continue;
        const bool stillExists = newMap.contains(oldNic.id);
        bool needsRecreate = !stillExists;
        if (stillExists) {
            const auto& next = newMap.value(oldNic.id);
            if (!isActive(next) ||
                next.mode != oldNic.mode ||
                next.nicModel != oldNic.nicModel ||
                next.macAddress != oldNic.macAddress ||
                next.internalPort != oldNic.internalPort ||
                next.bridgeInterface != oldNic.bridgeInterface) {
                needsRecreate = true;
            }
        }
        if (needsRecreate) {
            appendLog(QStringLiteral("[QMP NET] Hot-remove adapter %1 (%2)").arg(oldNic.id, oldNic.deviceId()));
            m_qmp->deviceDel(oldNic.deviceId());
            m_qmp->netdevDel(oldNic.id);
        }
    }

    // 2. Hot-add new/recreated adapters and update cable link state on unchanged adapters
    for (const auto& next : newAdapters) {
        if (!isActive(next)) continue;

        const bool hadOld = oldMap.contains(next.id) && isActive(oldMap.value(next.id));
        bool needsAdd = !hadOld;
        if (hadOld) {
            const auto& oldNic = oldMap.value(next.id);
            if (next.mode != oldNic.mode ||
                next.nicModel != oldNic.nicModel ||
                next.macAddress != oldNic.macAddress ||
                next.internalPort != oldNic.internalPort ||
                next.bridgeInterface != oldNic.bridgeInterface) {
                needsAdd = true;
            } else if (next.cableConnected != oldNic.cableConnected) {
                appendLog(QStringLiteral("[QMP NET] set_link %1 -> %2")
                              .arg(next.deviceId(), next.cableConnected ? QStringLiteral("UP") : QStringLiteral("DOWN")));
                m_qmp->setLink(next.deviceId(), next.cableConnected);
            }
        }

        if (needsAdd) {
            appendLog(QStringLiteral("[QMP NET] Hot-add adapter %1 (%2, %3, %4)")
                          .arg(next.id, next.mode, next.nicModel, next.macAddress));
            if (next.mode == QStringLiteral("bridged")) {
                m_qmp->netdevAddTap(next.id, next.bridgeInterface.trimmed());
            } else if (next.mode == QStringLiteral("internal")) {
                m_qmp->netdevAddSocketMcast(next.id, next.internalPort);
            } else {
                m_qmp->netdevAddUser(next.id);
            }
            m_qmp->deviceAddNic(next.deviceId(), next.nicModel, next.id, next.macAddress);
            if (!next.cableConnected) {
                m_qmp->setLink(next.deviceId(), false);
            }
        }
    }

    m_config.networkAdapters = newAdapters;
    return true;
}

void VmInstance::onProcessStarted() {
    appendLog(QStringLiteral("[QEMU] Proses dimulai (PID %1). Menghubungkan ke QMP 127.0.0.1:%2...")
                  .arg(m_process->processId())
                  .arg(m_activeQmpPort));
    m_qmp->connectToHost(QStringLiteral("127.0.0.1"), static_cast<quint16>(m_activeQmpPort));
}

void VmInstance::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_previewTimer->stop();
    m_pendingScreendumpId = -1;
    m_latestPreview = QPixmap();
    QFile::remove(m_previewTempFile);
    emit previewUpdated(m_config.id, m_latestPreview);

    m_qmp->disconnectFromHost();
    m_activeQmpPort = 0;
    m_lastQmpRunState.clear();

    if (exitStatus == QProcess::CrashExit) {
        appendLog(QStringLiteral("[QEMU] Proses berhenti tidak normal (crash, exitCode=%1).").arg(exitCode));
        setState(VmState::Error);
    } else if (exitCode != 0) {
        appendLog(QStringLiteral("[QEMU] Proses keluar dengan kode error %1.").arg(exitCode));
        setState(VmState::Error);
    } else {
        appendLog(QStringLiteral("[QEMU] VM dimatikan dengan normal."));
        setState(VmState::PoweredOff);
    }
}

void VmInstance::onProcessError(QProcess::ProcessError error) {
    if (error == QProcess::Crashed && m_state == VmState::Stopping) {
        return;
    }
    appendLog(QStringLiteral("[QEMU ERROR] %1").arg(m_process->errorString()));
    if (m_process->state() == QProcess::NotRunning) {
        setState(VmState::Error);
    }
}

void VmInstance::onStdoutReady() {
    const QString text = QString::fromLocal8Bit(m_process->readAllStandardOutput()).trimmed();
    if (!text.isEmpty()) {
        for (const QString& line : text.split(QLatin1Char('\n'))) {
            appendLog(QStringLiteral("[STDOUT] ") + line.trimmed());
        }
    }
}

void VmInstance::onStderrReady() {
    const QString text = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
    if (!text.isEmpty()) {
        for (const QString& line : text.split(QLatin1Char('\n'))) {
            appendLog(QStringLiteral("[STDERR] ") + line.trimmed());
        }
    }
}

void VmInstance::onQmpReady(const QString& version) {
    appendLog(QStringLiteral("[QMP] Terhubung & negosiasi kapabilitas berhasil: %1").arg(version));
    emit qmpReady(m_config.id, version);

    // Sync initial cable-disconnected adapters via QMP set_link
    for (const auto& nic : m_config.networkAdapters) {
        if (nic.enabled && nic.mode != QStringLiteral("none") && !nic.cableConnected) {
            m_qmp->setLink(nic.deviceId(), false);
        }
    }

    if (m_previewIntervalMs > 0) {
        m_previewTimer->start();
        requestPreviewNow();
    }
}

void VmInstance::onQmpEvent(const QString& eventName, const QJsonObject& /*data*/) {
    appendLog(QStringLiteral("[QMP EVENT] %1").arg(eventName));
    emit qmpEvent(m_config.id, eventName);

    if (eventName == QStringLiteral("STOP")) {
        setState(VmState::Paused);
    } else if (eventName == QStringLiteral("RESUME")) {
        setState(VmState::Running);
    } else if (eventName == QStringLiteral("SHUTDOWN") || eventName == QStringLiteral("POWERDOWN")) {
        setState(VmState::Stopping);
    } else if (eventName == QStringLiteral("RESET")) {
        setState(VmState::Running);
    }
}

void VmInstance::onQmpStatusUpdated(bool running, const QString& status) {
    m_lastQmpRunState = status;
    if (running) {
        setState(VmState::Running);
    } else if (status == QStringLiteral("paused")) {
        setState(VmState::Paused);
    } else if (status == QStringLiteral("shutdown")) {
        setState(VmState::Stopping);
    }
}

void VmInstance::onQmpResponse(int id, bool success, const QJsonObject& /*payload*/) {
    if (id >= 0 && id == m_pendingScreendumpId) {
        m_pendingScreendumpId = -1;
        if (success && QFileInfo::exists(m_previewTempFile)) {
            QImage img(m_previewTempFile);
            if (!img.isNull()) {
                m_latestPreview = QPixmap::fromImage(img);
                emit previewUpdated(m_config.id, m_latestPreview);
            }
        }
    }
}

void VmInstance::onPreviewTimerTick() {
    if (m_state == VmState::Running || m_state == VmState::Paused) {
        requestPreviewNow();
    }
}

void VmInstance::onQmpError(const QString& message) {
    appendLog(QStringLiteral("[QMP] ") + message);
}

void VmInstance::setState(VmState newState) {
    if (m_state != newState) {
        m_state = newState;
        emit stateChanged(m_config.id, newState);
    }
}

void VmInstance::appendLog(const QString& line) {
    const QString stamped = QStringLiteral("[%1] %2")
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), line);
    m_logs.append(stamped);
    if (m_logs.size() > 2000) {
        m_logs.removeFirst();
    }
    emit logAppended(m_config.id, stamped);
}

} // namespace qemubox
