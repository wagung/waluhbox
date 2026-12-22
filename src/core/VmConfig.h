#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace qemubox {

enum class VmState {
    PoweredOff,
    Starting,
    Running,
    Paused,
    Stopping,
    Error
};

QString vmStateToString(VmState state);

struct AppSettings {
    QString qemuBinaryPath;      // e.g., C:/Program Files/qemu/qemu-system-x86_64.exe
    QString qemuImgBinaryPath;   // e.g., C:/Program Files/qemu/qemu-img.exe
    QString defaultVmFolder;     // e.g., C:/Users/<user>/QemuBox VMs

    QJsonObject toJson() const;
    static AppSettings fromJson(const QJsonObject& obj);
    static AppSettings detectDefaults();
};

struct NetworkAdapterConfig {
    QString id;                                      // e.g., "net0", "net1"
    bool enabled = true;
    QString mode = QStringLiteral("user");           // "user" (NAT), "bridged" (TAP), "internal" (mcast), "none"
    QString nicModel = QStringLiteral("e1000");      // e1000, virtio-net-pci, rtl8139, e1000e
    QString macAddress;                              // 52:54:00:xx:xx:xx
    bool cableConnected = true;
    int internalPort = 12345;                        // Multicast port for internal LAN
    QString bridgeInterface;                         // Windows TAP adapter name for Bridged mode

    QString deviceId() const;                        // "nic0" corresponding to "net0"
    QJsonObject toJson() const;
    static NetworkAdapterConfig fromJson(const QJsonObject& obj, int fallbackIndex);
    static QString generateRandomMac();
};

struct VmConfig {
    QString id;
    QString name;
    QString osType = QStringLiteral("Linux (64-bit)");
    int memoryMb = 2048;
    int cpuCores = 2;
    QString machineType = QStringLiteral("q35");
    QString cpuModel = QStringLiteral("max");
    bool whpxKernelIrqchipOff = true;

    QString diskPath;
    int diskSizeGb = 20;
    QString isoPath;
    QString bootOrder = QStringLiteral("c"); // "c" = HDD first, "d" = CD-ROM first

    QString vgaModel = QStringLiteral("std");         // std, virtio, qxl, cirrus
    QString displayBackend = QStringLiteral("vnc");   // vnc, gtk, sdl
    QList<NetworkAdapterConfig> networkAdapters;      // Multi-NIC support
    int qmpPort = 0;                                  // 0 = auto-allocate ephemeral localhost port
    QString extraArgs;

    VmConfig();

    QJsonObject toJson() const;
    static VmConfig fromJson(const QJsonObject& obj);

    /// Builds the exact QEMU argument list enforcing -accel whpx and -qmp.
    QStringList buildQemuArguments(int resolvedQmpPort) const;
};

} // namespace qemubox
