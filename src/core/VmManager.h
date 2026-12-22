#pragma once

#include "core/VmConfig.h"
#include "core/VmInstance.h"
#include "core/WhpxChecker.h"

#include <QList>
#include <QObject>

namespace qemubox {

class VmManager : public QObject {
    Q_OBJECT

public:
    explicit VmManager(QObject* parent = nullptr);

    void load();
    void save() const;

    const AppSettings& settings() const { return m_settings; }
    void setSettings(const AppSettings& settings);

    const QList<VmInstance*>& instances() const { return m_instances; }
    VmInstance* findById(const QString& id) const;

    VmInstance* createVm(VmConfig config);
    bool updateVm(const VmConfig& config, QString* errorOut = nullptr);
    bool updateVmNetworkLive(const QString& id,
                             const QList<NetworkAdapterConfig>& newAdapters,
                             QString* errorOut = nullptr);
    bool removeVm(const QString& id, bool deleteDiskFile, QString* errorOut = nullptr);

    /// Creates a new QCOW2 disk image using qemu-img.
    bool createQcow2Disk(const QString& diskPath, int sizeGb, QString* errorOut = nullptr) const;

    /// Strictly checks WHPX before launching a VM.
    bool startVm(const QString& id, WhpxStatus* whpxStatusOut = nullptr, QString* errorOut = nullptr);

signals:
    void vmListChanged();
    void vmStateChanged(const QString& vmId, VmState newState);
    void vmLogAppended(const QString& vmId, const QString& line);
    void vmQmpReady(const QString& vmId, const QString& qemuVersion);
    void vmQmpTraffic(const QString& vmId, const QString& direction, const QString& jsonLine);
    void vmPreviewUpdated(const QString& vmId, const QPixmap& preview);

private:
    QString configDirectory() const;
    QString vmsFilePath() const;
    QString settingsFilePath() const;
    void wireInstanceSignals(VmInstance* instance);

    AppSettings m_settings;
    QList<VmInstance*> m_instances;
};

} // namespace qemubox
