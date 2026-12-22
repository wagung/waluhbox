#include "core/VmManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>

namespace qemubox {

VmManager::VmManager(QObject* parent)
    : QObject(parent)
    , m_settings(AppSettings::detectDefaults()) {}

QString VmManager::configDirectory() const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString VmManager::vmsFilePath() const {
    return QDir(configDirectory()).filePath(QStringLiteral("vms.json"));
}

QString VmManager::settingsFilePath() const {
    return QDir(configDirectory()).filePath(QStringLiteral("settings.json"));
}

void VmManager::load() {
    // Load application settings
    QFile settingsFile(settingsFilePath());
    if (settingsFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(settingsFile.readAll());
        if (doc.isObject()) {
            m_settings = AppSettings::fromJson(doc.object());
        }
    }

    // Load VMs
    qDeleteAll(m_instances);
    m_instances.clear();

    QFile vmsFile(vmsFilePath());
    if (vmsFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(vmsFile.readAll());
        if (doc.isArray()) {
            for (const QJsonValue& val : doc.array()) {
                if (val.isObject()) {
                    auto* inst = new VmInstance(VmConfig::fromJson(val.toObject()), this);
                    wireInstanceSignals(inst);
                    m_instances.append(inst);
                }
            }
        }
    }

    emit vmListChanged();
}

void VmManager::save() const {
    QFile settingsFile(settingsFilePath());
    if (settingsFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        settingsFile.write(QJsonDocument(m_settings.toJson()).toJson(QJsonDocument::Indented));
    }

    QJsonArray arr;
    for (const VmInstance* inst : m_instances) {
        arr.append(inst->config().toJson());
    }

    QFile vmsFile(vmsFilePath());
    if (vmsFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        vmsFile.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    }
}

void VmManager::setSettings(const AppSettings& settings) {
    m_settings = settings;
    save();
}

VmInstance* VmManager::findById(const QString& id) const {
    for (VmInstance* inst : m_instances) {
        if (inst->config().id == id) {
            return inst;
        }
    }
    return nullptr;
}

VmInstance* VmManager::createVm(VmConfig config) {
    if (config.id.isEmpty()) {
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    auto* inst = new VmInstance(config, this);
    wireInstanceSignals(inst);
    m_instances.append(inst);
    save();
    emit vmListChanged();
    return inst;
}

bool VmManager::updateVm(const VmConfig& config, QString* errorOut) {
    VmInstance* inst = findById(config.id);
    if (!inst) {
        if (errorOut) *errorOut = QStringLiteral("VM tidak ditemukan.");
        return false;
    }
    if (inst->state() != VmState::PoweredOff && inst->state() != VmState::Error) {
        // When running, only apply live network changes via QMP
        return updateVmNetworkLive(config.id, config.networkAdapters, errorOut);
    }
    inst->setConfig(config);
    save();
    emit vmListChanged();
    return true;
}

bool VmManager::updateVmNetworkLive(const QString& id,
                                    const QList<NetworkAdapterConfig>& newAdapters,
                                    QString* errorOut) {
    VmInstance* inst = findById(id);
    if (!inst) {
        if (errorOut) *errorOut = QStringLiteral("VM tidak ditemukan.");
        return false;
    }

    if (inst->state() == VmState::PoweredOff || inst->state() == VmState::Error) {
        VmConfig cfg = inst->config();
        cfg.networkAdapters = newAdapters;
        inst->setConfig(cfg);
        save();
        emit vmListChanged();
        return true;
    }

    if (!inst->applyLiveNetworkChanges(newAdapters, errorOut)) {
        return false;
    }
    save();
    emit vmListChanged();
    return true;
}

bool VmManager::removeVm(const QString& id, bool deleteDiskFile, QString* errorOut) {
    VmInstance* inst = findById(id);
    if (!inst) {
        if (errorOut) *errorOut = QStringLiteral("VM tidak ditemukan.");
        return false;
    }
    if (inst->state() != VmState::PoweredOff && inst->state() != VmState::Error) {
        if (errorOut) *errorOut = QStringLiteral("Tidak dapat menghapus VM yang sedang berjalan.");
        return false;
    }

    const QString diskPath = inst->config().diskPath;
    m_instances.removeOne(inst);
    inst->deleteLater();
    save();

    if (deleteDiskFile && !diskPath.isEmpty() && QFileInfo::exists(diskPath)) {
        QFile::remove(diskPath);
    }

    emit vmListChanged();
    return true;
}

bool VmManager::createQcow2Disk(const QString& diskPath, int sizeGb, QString* errorOut) const {
    if (!QFileInfo::exists(m_settings.qemuImgBinaryPath)) {
        if (errorOut) {
            *errorOut = QStringLiteral("qemu-img.exe tidak ditemukan di: %1")
                            .arg(m_settings.qemuImgBinaryPath);
        }
        return false;
    }

    QFileInfo fi(diskPath);
    QDir().mkpath(fi.absolutePath());

    QProcess proc;
    proc.start(m_settings.qemuImgBinaryPath,
               {QStringLiteral("create"),
                QStringLiteral("-f"),
                QStringLiteral("qcow2"),
                diskPath,
                QStringLiteral("%1G").arg(qMax(1, sizeGb))});

    if (!proc.waitForFinished(30000) || proc.exitCode() != 0) {
        if (errorOut) {
            *errorOut = QStringLiteral("Gagal membuat disk QCOW2: %1")
                            .arg(QString::fromLocal8Bit(proc.readAllStandardError()).trimmed());
        }
        return false;
    }
    return true;
}

bool VmManager::startVm(const QString& id, WhpxStatus* whpxStatusOut, QString* errorOut) {
    // Hard enforcement of Windows Hypervisor Platform (WHPX)
    const WhpxStatus status = WhpxChecker::check();
    if (whpxStatusOut) {
        *whpxStatusOut = status;
    }
    if (!status.ready) {
        if (errorOut) {
            *errorOut = QStringLiteral("Windows Hypervisor Platform (WHPX) tidak aktif. Eksekusi VM diblokir.");
        }
        return false;
    }

    VmInstance* inst = findById(id);
    if (!inst) {
        if (errorOut) *errorOut = QStringLiteral("VM tidak ditemukan.");
        return false;
    }

    return inst->start(m_settings.qemuBinaryPath, errorOut);
}

void VmManager::wireInstanceSignals(VmInstance* instance) {
    connect(instance, &VmInstance::stateChanged, this, &VmManager::vmStateChanged);
    connect(instance, &VmInstance::logAppended, this, &VmManager::vmLogAppended);
    connect(instance, &VmInstance::qmpReady, this, &VmManager::vmQmpReady);
    connect(instance, &VmInstance::qmpTraffic, this, &VmManager::vmQmpTraffic);
    connect(instance, &VmInstance::previewUpdated, this, &VmManager::vmPreviewUpdated);
}

} // namespace qemubox
