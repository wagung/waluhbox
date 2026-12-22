#pragma once

#include "core/VmConfig.h"

#include <QObject>
#include <QProcess>
#include <QString>

namespace qemubox {

enum class ImportSourceKind {
    Unknown,
    OvaAppliance,        // .ova
    VirtualBoxConfig,    // .vbox
    VirtualBoxDisk,      // .vdi
    VmwareConfig,        // .vmx
    VmwareDisk,          // .vmdk
    GenericDisk          // .vhd, .vhdx, .raw, .img, .qcow2
};

struct ImportInspection {
    bool valid = false;
    ImportSourceKind kind = ImportSourceKind::Unknown;
    QString kindLabel;
    QString sourceFile;

    QString vmName;
    QString osType = QStringLiteral("Linux (64-bit)");
    int memoryMb = 2048;
    int cpuCores = 2;
    QString sourceDiskPath;   // Resolved disk path (for .ova, relative disk name inside archive)
    QString notes;
    QString errorMessage;
};

class VmImporter : public QObject {
    Q_OBJECT

public:
    explicit VmImporter(QObject* parent = nullptr);
    ~VmImporter() override;

    /// Inspects an .ova, .vbox, .vmx, .vdi, .vmdk, .vhd, or .vhdx file to extract VM metadata.
    static ImportInspection inspectSource(const QString& filePath);

    /// Starts asynchronous extraction (for .ova) and disk conversion to QCOW2 via qemu-img.
    bool startImport(const ImportInspection& inspection,
                     const VmConfig& targetConfig,
                     const QString& qemuImgPath,
                     QString* errorOut = nullptr);

    void cancel();
    bool isRunning() const { return m_running; }

signals:
    void statusMessage(const QString& text);
    void progressChanged(int percent); // 0..100, or -1 for indeterminate
    void finished(bool success, const VmConfig& finalConfig, const QString& errorMessage);

private slots:
    void onTarFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onQemuImgReadyRead();
    void onQemuImgFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    static ImportInspection inspectVbox(const QString& vboxPath);
    static ImportInspection inspectVmx(const QString& vmxPath);
    static ImportInspection inspectOva(const QString& ovaPath);
    static void parseOvfXml(const QByteArray& xmlData, ImportInspection& out);
    static QString mapOsTypeString(const QString& raw);

    void startQemuImgConvert(const QString& inputDiskPath);
    void cleanupTempDir();

    QProcess* m_proc = nullptr;
    bool m_running = false;
    bool m_cancelled = false;
    bool m_stageIsTar = false;

    ImportInspection m_inspection;
    VmConfig m_targetConfig;
    QString m_qemuImgPath;
    QString m_tempExtractDir;
    QByteArray m_stderrAccum;
};

} // namespace qemubox
