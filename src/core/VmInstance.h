#pragma once

#include "core/QmpClient.h"
#include "core/VmConfig.h"

#include <QObject>
#include <QPixmap>
#include <QProcess>
#include <QStringList>
#include <QTimer>

namespace qemubox {

class VmInstance : public QObject {
    Q_OBJECT

public:
    explicit VmInstance(const VmConfig& config, QObject* parent = nullptr);
    ~VmInstance() override;

    const VmConfig& config() const { return m_config; }
    void setConfig(const VmConfig& config);

    VmState state() const { return m_state; }
    int activeQmpPort() const { return m_activeQmpPort; }
    QString qemuVersion() const { return m_qmp->qemuVersion(); }
    QString lastQmpRunState() const { return m_lastQmpRunState; }
    bool isQmpReady() const { return m_qmp->isReady(); }
    const QStringList& logLines() const { return m_logs; }
    const QStringList& qmpHistory() const { return m_qmpHistory; }
    const QPixmap& latestPreview() const { return m_latestPreview; }

    void setPreviewIntervalMs(int intervalMs); // 0 = paused
    void requestPreviewNow();

    QmpClient* qmpClient() const { return m_qmp; }

    bool start(const QString& qemuBinaryPath, QString* errorOut = nullptr);
    void pause();
    void resume();
    void reset();
    void acpiShutdown();
    void forcePowerOff();

    /// Applies network adapter additions, removals, and cable link toggles live via QMP.
    bool applyLiveNetworkChanges(const QList<NetworkAdapterConfig>& newAdapters, QString* errorOut = nullptr);

signals:
    void stateChanged(const QString& vmId, VmState newState);
    void logAppended(const QString& vmId, const QString& line);
    void qmpReady(const QString& vmId, const QString& qemuVersion);
    void qmpTraffic(const QString& vmId, const QString& direction, const QString& jsonLine);
    void qmpEvent(const QString& vmId, const QString& eventName);
    void previewUpdated(const QString& vmId, const QPixmap& preview);

private slots:
    void onProcessStarted();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);
    void onStdoutReady();
    void onStderrReady();
    void onQmpReady(const QString& version);
    void onQmpEvent(const QString& eventName, const QJsonObject& data);
    void onQmpStatusUpdated(bool running, const QString& status);
    void onQmpResponse(int id, bool success, const QJsonObject& payload);
    void onQmpError(const QString& message);
    void onPreviewTimerTick();

private:
    void setState(VmState newState);
    void appendLog(const QString& line);
    static int allocateEphemeralPort();

    VmConfig m_config;
    VmState m_state = VmState::PoweredOff;
    QProcess* m_process = nullptr;
    QmpClient* m_qmp = nullptr;
    int m_activeQmpPort = 0;
    QString m_lastQmpRunState;
    QStringList m_logs;
    QStringList m_qmpHistory;

    QTimer* m_previewTimer = nullptr;
    int m_previewIntervalMs = 1500;
    int m_pendingScreendumpId = -1;
    QString m_previewTempFile;
    QPixmap m_latestPreview;
};

} // namespace qemubox
