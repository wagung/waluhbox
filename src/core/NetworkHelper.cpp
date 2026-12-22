#include "core/NetworkHelper.h"

#include <QNetworkInterface>

#ifdef _WIN32
#include <winsock2.h>
#include <iphlpapi.h>
#include <windows.h>
#include <shellapi.h>
#include <vector>
#endif

namespace qemubox {

QList<HostNetworkAdapter> NetworkHelper::listHostAdapters() {
    QList<HostNetworkAdapter> result;

#ifdef _WIN32
    ULONG bufLen = 32768;
    std::vector<BYTE> buffer(bufLen);
    auto* addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());

    ULONG ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, addresses, &bufLen);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufLen);
        addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, addresses, &bufLen);
    }

    if (ret == NO_ERROR) {
        for (IP_ADAPTER_ADDRESSES* cur = addresses; cur != nullptr; cur = cur->Next) {
            if (cur->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;

            HostNetworkAdapter item;
            item.name = QString::fromWCharArray(cur->FriendlyName);
            item.description = QString::fromWCharArray(cur->Description);
            item.isUp = (cur->OperStatus == IfOperStatusUp);

            const QString descLower = item.description.toLower();
            const QString nameLower = item.name.toLower();
            item.isTap = descLower.contains(QStringLiteral("tap-windows")) ||
                         descLower.contains(QStringLiteral("openvpn")) ||
                         descLower.contains(QStringLiteral("tap adapter")) ||
                         nameLower.contains(QStringLiteral("tap"));

            if (!item.name.isEmpty()) {
                result.append(item);
            }
        }
    }
#else
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (iface.flags() & QNetworkInterface::IsLoopBack) continue;
        HostNetworkAdapter item;
        item.name = iface.humanReadableName();
        item.description = iface.name();
        item.isUp = iface.flags().testFlag(QNetworkInterface::IsUp);
        item.isTap = item.name.contains(QStringLiteral("tap"), Qt::CaseInsensitive);
        result.append(item);
    }
#endif

    // Put TAP adapters first so QEMU bridged users see them immediately
    std::stable_sort(result.begin(), result.end(), [](const HostNetworkAdapter& a, const HostNetworkAdapter& b) {
        if (a.isTap != b.isTap) return a.isTap > b.isTap;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    return result;
}

bool NetworkHelper::openNetworkConnections() {
#ifdef _WIN32
    HINSTANCE res = ShellExecuteW(nullptr, L"open", L"ncpa.cpl", nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(res) > 32;
#else
    return false;
#endif
}

} // namespace qemubox
