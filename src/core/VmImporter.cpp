#include "core/VmImporter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <QUuid>
#include <QXmlStreamReader>

namespace qemubox {

VmImporter::VmImporter(QObject* parent)
    : QObject(parent)
    , m_proc(new QProcess(this)) {}

VmImporter::~VmImporter() {
    cancel();
    cleanupTempDir();
}

QString VmImporter::mapOsTypeString(const QString& raw) {
    const QString lower = raw.toLower();
    if (lower.contains(QStringLiteral("win"))) return QStringLiteral("Windows 10/11 (64-bit)");
    if (lower.contains(QStringLiteral("ubuntu"))) return QStringLiteral("Ubuntu (64-bit)");
    if (lower.contains(QStringLiteral("debian"))) return QStringLiteral("Debian (64-bit)");
    if (lower.contains(QStringLiteral("linux")) || lower.contains(QStringLiteral("centos")) ||
        lower.contains(QStringLiteral("fedora")) || lower.contains(QStringLiteral("rhel")) ||
        lower.contains(QStringLiteral("arch")) || lower.contains(QStringLiteral("suse"))) {
        return QStringLiteral("Linux (64-bit)");
    }
    if (lower.contains(QStringLiteral("bsd"))) return QStringLiteral("BSD / Other (64-bit)");
    return QStringLiteral("Linux (64-bit)");
}

ImportInspection VmImporter::inspectSource(const QString& filePath) {
    ImportInspection info;
    info.sourceFile = QDir::toNativeSeparators(filePath);

    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        info.errorMessage = QStringLiteral("File tidak ditemukan: %1").arg(filePath);
        return info;
    }

    const QString ext = fi.suffix().toLower();
    if (ext == QStringLiteral("ova")) {
        return inspectOva(filePath);
    }
    if (ext == QStringLiteral("vbox")) {
        return inspectVbox(filePath);
    }
    if (ext == QStringLiteral("vmx")) {
        return inspectVmx(filePath);
    }
    if (ext == QStringLiteral("vdi")) {
        info.valid = true;
        info.kind = ImportSourceKind::VirtualBoxDisk;
        info.kindLabel = QStringLiteral("VirtualBox Disk Image (.vdi)");
        info.vmName = fi.completeBaseName();
        info.sourceDiskPath = QDir::toNativeSeparators(fi.absoluteFilePath());
        info.notes = QStringLiteral("Disk VirtualBox (.vdi) akan dikonversi ke QCOW2.");
        return info;
    }
    if (ext == QStringLiteral("vmdk")) {
        info.valid = true;
        info.kind = ImportSourceKind::VmwareDisk;
        info.kindLabel = QStringLiteral("VMware Workstation Disk (.vmdk)");
        info.vmName = fi.completeBaseName();
        info.sourceDiskPath = QDir::toNativeSeparators(fi.absoluteFilePath());
        info.notes = QStringLiteral("Disk VMware (.vmdk) akan dikonversi ke QCOW2.");
        return info;
    }
    if (ext == QStringLiteral("vhd") || ext == QStringLiteral("vhdx") ||
        ext == QStringLiteral("raw") || ext == QStringLiteral("img") ||
        ext == QStringLiteral("qcow2")) {
        info.valid = true;
        info.kind = ImportSourceKind::GenericDisk;
        info.kindLabel = QStringLiteral("Virtual Disk Image (.%1)").arg(ext);
        info.vmName = fi.completeBaseName();
        info.sourceDiskPath = QDir::toNativeSeparators(fi.absoluteFilePath());
        info.notes = QStringLiteral("Disk akan dikonversi/disalin ke format QCOW2.");
        return info;
    }

    info.errorMessage = QStringLiteral("Format file tidak didukung: .%1").arg(ext);
    return info;
}

ImportInspection VmImporter::inspectVbox(const QString& vboxPath) {
    ImportInspection info;
    info.sourceFile = QDir::toNativeSeparators(vboxPath);
    info.kind = ImportSourceKind::VirtualBoxConfig;
    info.kindLabel = QStringLiteral("VirtualBox VM (.vbox)");

    QFile f(vboxPath);
    if (!f.open(QIODevice::ReadOnly)) {
        info.errorMessage = QStringLiteral("Gagal membaca file .vbox: %1").arg(f.errorString());
        return info;
    }

    const QDir baseDir = QFileInfo(vboxPath).absoluteDir();
    QXmlStreamReader xml(&f);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        const QStringView tag = xml.name();
        const auto attrs = xml.attributes();

        if (tag == u"Machine") {
            info.vmName = attrs.value(QStringLiteral("name")).toString();
            const QString osAttr = attrs.value(QStringLiteral("OSType")).toString();
            if (!osAttr.isEmpty()) info.osType = mapOsTypeString(osAttr);
        } else if (tag == u"Memory") {
            const int ram = attrs.value(QStringLiteral("RAMSize")).toInt();
            if (ram >= 128) info.memoryMb = ram;
        } else if (tag == u"CPU") {
            const int count = attrs.value(QStringLiteral("count")).toInt();
            if (count >= 1) info.cpuCores = count;
        } else if (tag == u"HardDisk" && info.sourceDiskPath.isEmpty()) {
            const QString loc = attrs.value(QStringLiteral("location")).toString();
            if (!loc.isEmpty()) {
                QFileInfo diskFi(loc);
                const QString resolved = diskFi.isAbsolute() ? loc : baseDir.filePath(loc);
                info.sourceDiskPath = QDir::toNativeSeparators(QDir::cleanPath(resolved));
            }
        }
    }

    if (info.vmName.isEmpty()) {
        info.vmName = QFileInfo(vboxPath).completeBaseName();
    }

    if (info.sourceDiskPath.isEmpty() || !QFileInfo::exists(info.sourceDiskPath)) {
        // Fallback: search for a .vdi/.vmdk in the same folder
        const QStringList disks = baseDir.entryList(
            {QStringLiteral("*.vdi"), QStringLiteral("*.vmdk"), QStringLiteral("*.vhd")}, QDir::Files);
        if (!disks.isEmpty()) {
            info.sourceDiskPath = QDir::toNativeSeparators(baseDir.filePath(disks.first()));
        }
    }

    if (info.sourceDiskPath.isEmpty() || !QFileInfo::exists(info.sourceDiskPath)) {
        info.errorMessage = QStringLiteral("File disk VirtualBox (.vdi/.vmdk) yang direferensikan di .vbox tidak ditemukan.");
        return info;
    }

    info.valid = true;
    info.notes = QStringLiteral("Metadata VirtualBox terbaca. Disk akan dikonversi otomatis ke QCOW2.");
    return info;
}

ImportInspection VmImporter::inspectVmx(const QString& vmxPath) {
    ImportInspection info;
    info.sourceFile = QDir::toNativeSeparators(vmxPath);
    info.kind = ImportSourceKind::VmwareConfig;
    info.kindLabel = QStringLiteral("VMware Workstation VM (.vmx)");

    QFile f(vmxPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        info.errorMessage = QStringLiteral("Gagal membaca file .vmx: %1").arg(f.errorString());
        return info;
    }

    const QDir baseDir = QFileInfo(vmxPath).absoluteDir();
    QTextStream in(&f);
    QString candidateDisk;

    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;

        const QString key = line.left(eq).trimmed().toLower();
        QString val = line.mid(eq + 1).trimmed();
        if (val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"')) && val.size() >= 2) {
            val = val.mid(1, val.size() - 2);
        }

        if (key == QStringLiteral("displayname")) {
            info.vmName = val;
        } else if (key == QStringLiteral("guestos")) {
            info.osType = mapOsTypeString(val);
        } else if (key == QStringLiteral("memsize")) {
            const int ram = val.toInt();
            if (ram >= 128) info.memoryMb = ram;
        } else if (key == QStringLiteral("numvcpus")) {
            const int cpus = val.toInt();
            if (cpus >= 1) info.cpuCores = cpus;
        } else if (candidateDisk.isEmpty() && key.endsWith(QStringLiteral(".filename")) &&
                   val.endsWith(QStringLiteral(".vmdk"), Qt::CaseInsensitive)) {
            candidateDisk = val;
        }
    }

    if (info.vmName.isEmpty()) {
        info.vmName = QFileInfo(vmxPath).completeBaseName();
    }

    if (!candidateDisk.isEmpty()) {
        QFileInfo diskFi(candidateDisk);
        const QString resolved = diskFi.isAbsolute() ? candidateDisk : baseDir.filePath(candidateDisk);
        info.sourceDiskPath = QDir::toNativeSeparators(QDir::cleanPath(resolved));
    }

    if (info.sourceDiskPath.isEmpty() || !QFileInfo::exists(info.sourceDiskPath)) {
        const QStringList disks = baseDir.entryList({QStringLiteral("*.vmdk")}, QDir::Files);
        for (const QString& d : disks) {
            if (!d.contains(QStringLiteral("-flat.vmdk"), Qt::CaseInsensitive) &&
                !d.contains(QStringLiteral("-s0"), Qt::CaseInsensitive)) {
                info.sourceDiskPath = QDir::toNativeSeparators(baseDir.filePath(d));
                break;
            }
        }
        if (info.sourceDiskPath.isEmpty() && !disks.isEmpty()) {
            info.sourceDiskPath = QDir::toNativeSeparators(baseDir.filePath(disks.first()));
        }
    }

    if (info.sourceDiskPath.isEmpty() || !QFileInfo::exists(info.sourceDiskPath)) {
        info.errorMessage = QStringLiteral("File disk VMware (.vmdk) yang direferensikan di .vmx tidak ditemukan.");
        return info;
    }

    info.valid = true;
    info.notes = QStringLiteral("Metadata VMware Workstation terbaca. Disk VMDK akan dikonversi otomatis ke QCOW2.");
    return info;
}

void VmImporter::parseOvfXml(const QByteArray& xmlData, ImportInspection& out) {
    QXmlStreamReader xml(xmlData);
    QString currentResourceType;
    QString currentQuantity;
    QString currentUnits;
    bool inVirtualSystem = false;
    bool inOsSection = false;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            const auto attrs = xml.attributes();

            if (tag == QStringLiteral("File") && out.sourceDiskPath.isEmpty()) {
                const QString href = attrs.value(QStringLiteral("href")).toString();
                if (href.endsWith(QStringLiteral(".vmdk"), Qt::CaseInsensitive) ||
                    href.endsWith(QStringLiteral(".vdi"), Qt::CaseInsensitive) ||
                    href.endsWith(QStringLiteral(".vhd"), Qt::CaseInsensitive)) {
                    out.sourceDiskPath = href;
                }
            } else if (tag == QStringLiteral("VirtualSystem")) {
                inVirtualSystem = true;
            } else if (tag == QStringLiteral("OperatingSystemSection")) {
                inOsSection = true;
            } else if (tag == QStringLiteral("Name") && inVirtualSystem && out.vmName.isEmpty()) {
                out.vmName = xml.readElementText().trimmed();
            } else if (tag == QStringLiteral("Description") && inOsSection) {
                const QString desc = xml.readElementText().trimmed();
                if (!desc.isEmpty()) out.osType = mapOsTypeString(desc);
            } else if (tag == QStringLiteral("Item")) {
                currentResourceType.clear();
                currentQuantity.clear();
                currentUnits.clear();
            } else if (tag == QStringLiteral("ResourceType")) {
                currentResourceType = xml.readElementText().trimmed();
            } else if (tag == QStringLiteral("VirtualQuantity")) {
                currentQuantity = xml.readElementText().trimmed();
            } else if (tag == QStringLiteral("AllocationUnits")) {
                currentUnits = xml.readElementText().trimmed().toLower();
            }
        } else if (xml.isEndElement()) {
            const QString tag = xml.name().toString();
            if (tag == QStringLiteral("VirtualSystem")) {
                inVirtualSystem = false;
            } else if (tag == QStringLiteral("OperatingSystemSection")) {
                inOsSection = false;
            } else if (tag == QStringLiteral("Item")) {
                if (currentResourceType == QStringLiteral("3")) { // CPU
                    const int c = currentQuantity.toInt();
                    if (c >= 1) out.cpuCores = c;
                } else if (currentResourceType == QStringLiteral("4")) { // Memory
                    qint64 q = currentQuantity.toLongLong();
                    if (currentUnits.contains(QStringLiteral("giga")) || currentUnits.contains(QStringLiteral("2^30"))) {
                        q *= 1024;
                    } else if (currentUnits.contains(QStringLiteral("kilo")) || currentUnits.contains(QStringLiteral("2^10"))) {
                        q /= 1024;
                    }
                    if (q >= 128 && q <= 131072) out.memoryMb = static_cast<int>(q);
                }
            }
        }
    }
}

ImportInspection VmImporter::inspectOva(const QString& ovaPath) {
    ImportInspection info;
    info.sourceFile = QDir::toNativeSeparators(ovaPath);
    info.kind = ImportSourceKind::OvaAppliance;
    info.kindLabel = QStringLiteral("Open Virtualization Appliance (.ova)");
    info.vmName = QFileInfo(ovaPath).completeBaseName();

    // List contents of .ova using Windows built-in tar.exe
    QProcess tarList;
    tarList.start(QStringLiteral("tar.exe"), {QStringLiteral("-tf"), ovaPath});
    if (!tarList.waitForFinished(15000) || tarList.exitCode() != 0) {
        info.errorMessage = QStringLiteral("Gagal membaca arsip .ova dengan tar.exe: %1")
                                .arg(QString::fromLocal8Bit(tarList.readAllStandardError()).trimmed());
        return info;
    }

    const QStringList entries = QString::fromLocal8Bit(tarList.readAllStandardOutput())
                                    .split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);
    QString ovfEntry;
    QString diskEntry;
    for (const QString& entry : entries) {
        const QString trimmed = entry.trimmed();
        if (ovfEntry.isEmpty() && trimmed.endsWith(QStringLiteral(".ovf"), Qt::CaseInsensitive)) {
            ovfEntry = trimmed;
        }
        if (diskEntry.isEmpty() &&
            (trimmed.endsWith(QStringLiteral(".vmdk"), Qt::CaseInsensitive) ||
             trimmed.endsWith(QStringLiteral(".vdi"), Qt::CaseInsensitive) ||
             trimmed.endsWith(QStringLiteral(".vhd"), Qt::CaseInsensitive))) {
            diskEntry = trimmed;
        }
    }

    // Extract only the .ovf XML descriptor to stdout for instant metadata inspection
    if (!ovfEntry.isEmpty()) {
        QProcess tarOvf;
        tarOvf.start(QStringLiteral("tar.exe"), {QStringLiteral("-xOf"), ovaPath, ovfEntry});
        if (tarOvf.waitForFinished(10000) && tarOvf.exitCode() == 0) {
            parseOvfXml(tarOvf.readAllStandardOutput(), info);
        }
    }

    if (info.sourceDiskPath.isEmpty()) {
        info.sourceDiskPath = diskEntry;
    }

    if (info.sourceDiskPath.isEmpty()) {
        info.errorMessage = QStringLiteral("Tidak ditemukan file disk (.vmdk/.vdi/.vhd) di dalam arsip .ova.");
        return info;
    }

    info.valid = true;
    info.notes = QStringLiteral("Arsip .ova berisi disk \"%1\". Saat import, disk akan diekstrak lalu dikonversi ke QCOW2.")
                     .arg(info.sourceDiskPath);
    return info;
}

bool VmImporter::startImport(const ImportInspection& inspection,
                             const VmConfig& targetConfig,
                             const QString& qemuImgPath,
                             QString* errorOut) {
    if (m_running) {
        if (errorOut) *errorOut = QStringLiteral("Proses import sedang berjalan.");
        return false;
    }
    if (!inspection.valid) {
        if (errorOut) *errorOut = inspection.errorMessage;
        return false;
    }
    if (!QFileInfo::exists(qemuImgPath)) {
        if (errorOut) *errorOut = QStringLiteral("qemu-img.exe tidak ditemukan di: %1").arg(qemuImgPath);
        return false;
    }

    m_inspection = inspection;
    m_targetConfig = targetConfig;
    m_qemuImgPath = qemuImgPath;
    m_cancelled = false;
    m_running = true;
    m_stderrAccum.clear();

    QDir().mkpath(QFileInfo(m_targetConfig.diskPath).absolutePath());

    if (m_inspection.kind == ImportSourceKind::OvaAppliance) {
        // Stage 1: Extract OVA archive to temporary directory
        cleanupTempDir();
        m_tempExtractDir = QDir::toNativeSeparators(
            QDir::temp().filePath(QStringLiteral("waluhbox_ova_%1")
                                      .arg(QUuid::createUuid().toString(QUuid::WithoutBraces))));
        QDir().mkpath(m_tempExtractDir);

        m_stageIsTar = true;
        m_proc->disconnect(this);
        connect(m_proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                this, &VmImporter::onTarFinished);

        emit statusMessage(tr("Mengekstrak arsip .ova..."));
        emit progressChanged(-1);
        m_proc->start(QStringLiteral("tar.exe"),
                      {QStringLiteral("-xf"), m_inspection.sourceFile, QStringLiteral("-C"), m_tempExtractDir});
        if (!m_proc->waitForStarted(5000)) {
            m_running = false;
            cleanupTempDir();
            if (errorOut) *errorOut = QStringLiteral("Gagal menjalankan tar.exe untuk ekstraksi .ova.");
            return false;
        }
        return true;
    }

    // Direct conversion from .vdi / .vmdk / .vhd / .vhdx / etc.
    startQemuImgConvert(m_inspection.sourceDiskPath);
    return true;
}

void VmImporter::onTarFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    if (m_cancelled) {
        m_running = false;
        cleanupTempDir();
        emit finished(false, m_targetConfig, tr("Proses import dibatalkan oleh pengguna."));
        return;
    }

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString err = QString::fromLocal8Bit(m_proc->readAllStandardError()).trimmed();
        m_running = false;
        cleanupTempDir();
        emit finished(false, m_targetConfig,
                      tr("Gagal mengekstrak file .ova (kode %1): %2").arg(exitCode).arg(err));
        return;
    }

    // Locate extracted disk file
    QString extractedDisk = QDir(m_tempExtractDir).filePath(m_inspection.sourceDiskPath);
    if (!QFileInfo::exists(extractedDisk)) {
        QDirIterator it(m_tempExtractDir,
                        {QStringLiteral("*.vmdk"), QStringLiteral("*.vdi"), QStringLiteral("*.vhd")},
                        QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) {
            extractedDisk = it.next();
        }
    }

    if (!QFileInfo::exists(extractedDisk)) {
        m_running = false;
        cleanupTempDir();
        emit finished(false, m_targetConfig, tr("File disk tidak ditemukan setelah ekstraksi .ova."));
        return;
    }

    startQemuImgConvert(QDir::toNativeSeparators(extractedDisk));
}

void VmImporter::startQemuImgConvert(const QString& inputDiskPath) {
    m_stageIsTar = false;
    m_stderrAccum.clear();
    m_proc->disconnect(this);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &VmImporter::onQemuImgReadyRead);
    connect(m_proc, &QProcess::readyReadStandardError, this, &VmImporter::onQemuImgReadyRead);
    connect(m_proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &VmImporter::onQemuImgFinished);

    emit statusMessage(tr("Mengonversi disk ke QCOW2 (%1)...").arg(QFileInfo(inputDiskPath).fileName()));
    emit progressChanged(0);

    // qemu-img convert -p -O qcow2 <input> <output.qcow2>
    m_proc->start(m_qemuImgPath,
                  {QStringLiteral("convert"),
                   QStringLiteral("-p"),
                   QStringLiteral("-O"),
                   QStringLiteral("qcow2"),
                   inputDiskPath,
                   m_targetConfig.diskPath});

    if (!m_proc->waitForStarted(5000)) {
        m_running = false;
        cleanupTempDir();
        emit finished(false, m_targetConfig, tr("Gagal menjalankan qemu-img.exe: %1").arg(m_proc->errorString()));
    }
}

void VmImporter::onQemuImgReadyRead() {
    const QByteArray out = m_proc->readAllStandardOutput();
    const QByteArray err = m_proc->readAllStandardError();
    if (!err.isEmpty()) m_stderrAccum.append(err);

    const QString text = QString::fromLocal8Bit(out + err);
    // Parse qemu-img progress pattern: "(45.20/100%)"
    static const QRegularExpression re(QStringLiteral(R"(\((\d+(?:\.\d+)?)/100%\))"));
    auto it = re.globalMatch(text);
    int lastPct = -1;
    while (it.hasNext()) {
        const auto m = it.next();
        lastPct = qBound(0, static_cast<int>(m.captured(1).toDouble()), 100);
    }
    if (lastPct >= 0) {
        emit progressChanged(lastPct);
    }
}

void VmImporter::onQemuImgFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_running = false;
    cleanupTempDir();

    if (m_cancelled) {
        QFile::remove(m_targetConfig.diskPath);
        emit finished(false, m_targetConfig, tr("Proses migrasi dibatalkan."));
        return;
    }

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        QFile::remove(m_targetConfig.diskPath);
        const QString err = QString::fromLocal8Bit(m_stderrAccum).trimmed();
        emit finished(false, m_targetConfig,
                      tr("Konversi disk qemu-img gagal (kode %1): %2").arg(exitCode).arg(err));
        return;
    }

    emit progressChanged(100);
    emit statusMessage(tr("Migrasi selesai! Disk QCOW2 siap dijalankan."));
    emit finished(true, m_targetConfig, QString());
}

void VmImporter::cancel() {
    if (!m_running) return;
    m_cancelled = true;
    if (m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(3000);
    }
}

void VmImporter::cleanupTempDir() {
    if (!m_tempExtractDir.isEmpty()) {
        QDir(m_tempExtractDir).removeRecursively();
        m_tempExtractDir.clear();
    }
}

} // namespace qemubox
