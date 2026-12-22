#include "core/VmConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QUuid>

namespace qemubox {

QString vmStateToString(VmState state) {
    switch (state) {
    case VmState::PoweredOff: return QStringLiteral("Powered Off");
    case VmState::Starting:   return QStringLiteral("Starting");
    case VmState::Running:    return QStringLiteral("Running");
    case VmState::Paused:     return QStringLiteral("Paused");
    case VmState::Stopping:   return QStringLiteral("Stopping");
    case VmState::Error:      return QStringLiteral("Error");
    }
    return QStringLiteral("Unknown");
}

namespace {

QString findExecutableInCandidates(const QString& exeName, const QStringList& preferredDirs) {
    // Check bundled / preferred directories FIRST so a local qemu/ folder next to WaluhBox.exe always wins.
    for (const QString& dir : preferredDirs) {
        if (dir.isEmpty()) continue;
        const QString candidate = QDir(dir).filePath(exeName);
        if (QFileInfo::exists(candidate) && QFileInfo(candidate).isFile()) {
            return QDir::toNativeSeparators(candidate);
        }
    }
    const QString fromPath = QStandardPaths::findExecutable(exeName);
    if (!fromPath.isEmpty()) {
        return QDir::toNativeSeparators(fromPath);
    }
    return {};
}

} // namespace

QJsonObject AppSettings::toJson() const {
    return QJsonObject{
        {QStringLiteral("qemuBinaryPath"), qemuBinaryPath},
        {QStringLiteral("qemuImgBinaryPath"), qemuImgBinaryPath},
        {QStringLiteral("defaultVmFolder"), defaultVmFolder}
    };
}

AppSettings AppSettings::fromJson(const QJsonObject& obj) {
    AppSettings s = detectDefaults();
    if (obj.contains(QStringLiteral("qemuBinaryPath"))) {
        const QString val = obj.value(QStringLiteral("qemuBinaryPath")).toString().trimmed();
        if (!val.isEmpty() && QFileInfo::exists(val)) s.qemuBinaryPath = val;
    }
    if (obj.contains(QStringLiteral("qemuImgBinaryPath"))) {
        const QString val = obj.value(QStringLiteral("qemuImgBinaryPath")).toString().trimmed();
        if (!val.isEmpty() && QFileInfo::exists(val)) s.qemuImgBinaryPath = val;
    }
    if (obj.contains(QStringLiteral("defaultVmFolder"))) {
        const QString val = obj.value(QStringLiteral("defaultVmFolder")).toString().trimmed();
        if (!val.isEmpty()) s.defaultVmFolder = val;
    }
    return s;
}

AppSettings AppSettings::detectDefaults() {
    AppSettings s;
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList searchDirs = {
        QDir(appDir).filePath(QStringLiteral("qemu")),
        appDir,
        QStringLiteral("C:/Program Files/qemu"),
        QStringLiteral("C:/Program Files (x86)/qemu"),
        QStringLiteral("C:/msys64/ucrt64/bin"),
        QStringLiteral("C:/msys64/mingw64/bin"),
        QStringLiteral("C:/qemu")
    };

#ifdef _WIN32
    s.qemuBinaryPath = findExecutableInCandidates(QStringLiteral("qemu-system-x86_64.exe"), searchDirs);
    if (s.qemuBinaryPath.isEmpty()) {
        s.qemuBinaryPath = QDir::toNativeSeparators(QDir(appDir).filePath(QStringLiteral("qemu/qemu-system-x86_64.exe")));
    }
    s.qemuImgBinaryPath = findExecutableInCandidates(QStringLiteral("qemu-img.exe"), searchDirs);
    if (s.qemuImgBinaryPath.isEmpty()) {
        s.qemuImgBinaryPath = QDir::toNativeSeparators(QDir(appDir).filePath(QStringLiteral("qemu/qemu-img.exe")));
    }
#else
    s.qemuBinaryPath = findExecutableInCandidates(QStringLiteral("qemu-system-x86_64"), {});
    s.qemuImgBinaryPath = findExecutableInCandidates(QStringLiteral("qemu-img"), {});
#endif

    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    s.defaultVmFolder = QDir::toNativeSeparators(QDir(home).filePath(QStringLiteral("WaluhBox VMs")));
    return s;
}

QString NetworkAdapterConfig::generateRandomMac() {
    auto* rng = QRandomGenerator::global();
    return QStringLiteral("52:54:00:%1:%2:%3")
        .arg(rng->bounded(256), 2, 16, QLatin1Char('0'))
        .arg(rng->bounded(256), 2, 16, QLatin1Char('0'))
        .arg(rng->bounded(256), 2, 16, QLatin1Char('0'));
}

QString NetworkAdapterConfig::deviceId() const {
    if (id.startsWith(QStringLiteral("net"))) {
        return QStringLiteral("nic") + id.mid(3);
    }
    return QStringLiteral("nic_") + id;
}

QJsonObject NetworkAdapterConfig::toJson() const {
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("mode"), mode},
        {QStringLiteral("nicModel"), nicModel},
        {QStringLiteral("macAddress"), macAddress},
        {QStringLiteral("cableConnected"), cableConnected},
        {QStringLiteral("internalPort"), internalPort},
        {QStringLiteral("bridgeInterface"), bridgeInterface}
    };
}

NetworkAdapterConfig NetworkAdapterConfig::fromJson(const QJsonObject& obj, int fallbackIndex) {
    NetworkAdapterConfig nic;
    nic.id = obj.value(QStringLiteral("id")).toString();
    if (nic.id.isEmpty()) {
        nic.id = QStringLiteral("net%1").arg(fallbackIndex);
    }
    nic.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    nic.mode = obj.value(QStringLiteral("mode")).toString(QStringLiteral("user"));
    nic.nicModel = obj.value(QStringLiteral("nicModel")).toString(QStringLiteral("e1000"));
    nic.macAddress = obj.value(QStringLiteral("macAddress")).toString();
    if (nic.macAddress.isEmpty()) {
        nic.macAddress = generateRandomMac();
    }
    nic.cableConnected = obj.value(QStringLiteral("cableConnected")).toBool(true);
    nic.internalPort = obj.value(QStringLiteral("internalPort")).toInt(12345);
    nic.bridgeInterface = obj.value(QStringLiteral("bridgeInterface")).toString();
    return nic;
}

VmConfig::VmConfig() {
    NetworkAdapterConfig defaultNic;
    defaultNic.id = QStringLiteral("net0");
    defaultNic.enabled = true;
    defaultNic.mode = QStringLiteral("user");
    defaultNic.nicModel = QStringLiteral("e1000");
    defaultNic.macAddress = NetworkAdapterConfig::generateRandomMac();
    defaultNic.cableConnected = true;
    networkAdapters.append(defaultNic);
}

QJsonObject VmConfig::toJson() const {
    QJsonArray nicArr;
    for (const auto& nic : networkAdapters) {
        nicArr.append(nic.toJson());
    }
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("osType"), osType},
        {QStringLiteral("memoryMb"), memoryMb},
        {QStringLiteral("cpuCores"), cpuCores},
        {QStringLiteral("machineType"), machineType},
        {QStringLiteral("cpuModel"), cpuModel},
        {QStringLiteral("whpxKernelIrqchipOff"), whpxKernelIrqchipOff},
        {QStringLiteral("diskPath"), diskPath},
        {QStringLiteral("diskSizeGb"), diskSizeGb},
        {QStringLiteral("isoPath"), isoPath},
        {QStringLiteral("bootOrder"), bootOrder},
        {QStringLiteral("vgaModel"), vgaModel},
        {QStringLiteral("displayBackend"), displayBackend},
        {QStringLiteral("networkAdapters"), nicArr},
        {QStringLiteral("qmpPort"), qmpPort},
        {QStringLiteral("extraArgs"), extraArgs}
    };
}

VmConfig VmConfig::fromJson(const QJsonObject& obj) {
    VmConfig cfg;
    cfg.id = obj.value(QStringLiteral("id")).toString();
    if (cfg.id.isEmpty()) {
        cfg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    cfg.name = obj.value(QStringLiteral("name")).toString(QStringLiteral("Unnamed VM"));
    cfg.osType = obj.value(QStringLiteral("osType")).toString(QStringLiteral("Linux (64-bit)"));
    cfg.memoryMb = obj.value(QStringLiteral("memoryMb")).toInt(2048);
    cfg.cpuCores = obj.value(QStringLiteral("cpuCores")).toInt(2);
    cfg.machineType = obj.value(QStringLiteral("machineType")).toString(QStringLiteral("q35"));
    cfg.cpuModel = obj.value(QStringLiteral("cpuModel")).toString(QStringLiteral("max"));
    cfg.whpxKernelIrqchipOff = obj.value(QStringLiteral("whpxKernelIrqchipOff")).toBool(true);
    cfg.diskPath = obj.value(QStringLiteral("diskPath")).toString();
    cfg.diskSizeGb = obj.value(QStringLiteral("diskSizeGb")).toInt(20);
    cfg.isoPath = obj.value(QStringLiteral("isoPath")).toString();
    cfg.bootOrder = obj.value(QStringLiteral("bootOrder")).toString(QStringLiteral("c"));
    cfg.vgaModel = obj.value(QStringLiteral("vgaModel")).toString(QStringLiteral("std"));
    cfg.displayBackend = obj.value(QStringLiteral("displayBackend")).toString(QStringLiteral("vnc"));

    cfg.networkAdapters.clear();
    if (obj.contains(QStringLiteral("networkAdapters")) && obj.value(QStringLiteral("networkAdapters")).isArray()) {
        const QJsonArray arr = obj.value(QStringLiteral("networkAdapters")).toArray();
        for (int i = 0; i < arr.size(); ++i) {
            if (arr.at(i).isObject()) {
                cfg.networkAdapters.append(NetworkAdapterConfig::fromJson(arr.at(i).toObject(), i));
            }
        }
    } else {
        // Migrate legacy single-adapter config seamlessly
        NetworkAdapterConfig nic;
        nic.id = QStringLiteral("net0");
        nic.enabled = true;
        nic.mode = obj.value(QStringLiteral("networkMode")).toString(QStringLiteral("user"));
        nic.nicModel = obj.value(QStringLiteral("nicModel")).toString(QStringLiteral("e1000"));
        nic.macAddress = NetworkAdapterConfig::generateRandomMac();
        nic.cableConnected = true;
        cfg.networkAdapters.append(nic);
    }

    cfg.qmpPort = obj.value(QStringLiteral("qmpPort")).toInt(0);
    cfg.extraArgs = obj.value(QStringLiteral("extraArgs")).toString();
    return cfg;
}

QStringList VmConfig::buildQemuArguments(int resolvedQmpPort) const {
    QStringList args;

    // Name & Machine
    args << QStringLiteral("-name") << QStringLiteral("%1 (WaluhBox WHPX)").arg(name);
    args << QStringLiteral("-machine") << QStringLiteral("type=%1").arg(machineType);

    // Mandatory Windows Hypervisor Platform (WHPX) acceleration
    if (whpxKernelIrqchipOff) {
        args << QStringLiteral("-accel") << QStringLiteral("whpx,kernel-irqchip=off");
    } else {
        args << QStringLiteral("-accel") << QStringLiteral("whpx");
    }

    // CPU & RAM
    args << QStringLiteral("-cpu") << cpuModel;
    args << QStringLiteral("-smp") << QString::number(qMax(1, cpuCores));
    args << QStringLiteral("-m") << QString::number(qMax(256, memoryMb));

    // QMP server socket (JSON control channel)
    args << QStringLiteral("-qmp")
         << QStringLiteral("tcp:127.0.0.1:%1,server,nowait").arg(resolvedQmpPort);

    // Primary virtual disk
    if (!diskPath.trimmed().isEmpty()) {
        args << QStringLiteral("-drive")
             << QStringLiteral("file=%1,format=qcow2,if=ide,index=0,media=disk").arg(diskPath);
    }

    // Optical ISO media
    if (!isoPath.trimmed().isEmpty()) {
        args << QStringLiteral("-drive")
             << QStringLiteral("file=%1,media=cdrom,index=1,if=ide").arg(isoPath);
    }

    // Boot order
    if (!bootOrder.trimmed().isEmpty()) {
        args << QStringLiteral("-boot") << QStringLiteral("order=%1,menu=on").arg(bootOrder);
    }

    // Display & Graphics
    args << QStringLiteral("-vga") << vgaModel;
    if (displayBackend == QStringLiteral("vnc")) {
        args << QStringLiteral("-display") << QStringLiteral("vnc=127.0.0.1:0");
    } else if (!displayBackend.trimmed().isEmpty()) {
        args << QStringLiteral("-display") << displayBackend;
    }

    // USB tablet for smooth mouse pointer integration
    args << QStringLiteral("-usb") << QStringLiteral("-device") << QStringLiteral("usb-tablet");

    // Multi-adapter Networking
    int activeNics = 0;
    for (int i = 0; i < networkAdapters.size(); ++i) {
        const auto& nic = networkAdapters.at(i);
        if (!nic.enabled || nic.mode == QStringLiteral("none")) {
            continue;
        }
        const QString netId = nic.id.isEmpty() ? QStringLiteral("net%1").arg(i) : nic.id;
        const QString devId = nic.deviceId();
        const QString mac = nic.macAddress.isEmpty() ? NetworkAdapterConfig::generateRandomMac() : nic.macAddress;

        if (nic.mode == QStringLiteral("bridged")) {
            const QString ifname = nic.bridgeInterface.trimmed();
            if (ifname.isEmpty()) {
                continue;
            }
            args << QStringLiteral("-netdev")
                 << QStringLiteral("tap,id=%1,ifname=%2").arg(netId, ifname);
        } else if (nic.mode == QStringLiteral("internal")) {
            args << QStringLiteral("-netdev")
                 << QStringLiteral("socket,id=%1,mcast=230.0.0.1:%2").arg(netId).arg(nic.internalPort);
        } else {
            args << QStringLiteral("-netdev") << QStringLiteral("user,id=%1").arg(netId);
        }
        args << QStringLiteral("-device")
             << QStringLiteral("%1,netdev=%2,id=%3,mac=%4").arg(nic.nicModel, netId, devId, mac);
        ++activeNics;
    }
    if (activeNics == 0) {
        args << QStringLiteral("-nic") << QStringLiteral("none");
    }

    // Extra user-specified args (whitespace separated)
    const QString trimmedExtra = extraArgs.trimmed();
    if (!trimmedExtra.isEmpty()) {
        args << QProcess::splitCommand(trimmedExtra);
    }

    return args;
}

} // namespace qemubox
