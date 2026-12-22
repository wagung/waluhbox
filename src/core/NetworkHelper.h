#pragma once

#include <QList>
#include <QString>

namespace qemubox {

struct HostNetworkAdapter {
    QString name;         // Windows connection name (used as QEMU tap ifname=...)
    QString description;  // Hardware / driver description (e.g., "TAP-Windows Adapter V9", "Intel Wi-Fi 6")
    bool isTap = false;
    bool isUp = false;
};

class NetworkHelper {
public:
    /// Enumerates host network interfaces on Windows, marking TAP-Windows adapters.
    static QList<HostNetworkAdapter> listHostAdapters();

    /// Opens Windows Network Connections (ncpa.cpl) so the user can create a Windows Network Bridge.
    static bool openNetworkConnections();
};

} // namespace qemubox
