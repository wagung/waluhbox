#pragma once

#include <QString>
#include <QStringList>

namespace qemubox {

struct WhpxStatus {
    bool isSupportedOs = false;
    bool dllLoaded = false;              // WinHvPlatform.dll present
    bool hypervisorPresent = false;      // WHvGetCapability(HypervisorPresent) == TRUE
    bool virtFirmwareEnabled = false;    // Hardware VT-x / AMD-V enabled in BIOS/UEFI
    bool ready = false;                  // True ONLY if WHPX is fully active and usable
    QString summary;
    QString details;
    QStringList remediationSteps;
};

class WhpxChecker {
public:
    /// Performs a native check of Windows Hypervisor Platform (WHPX) availability.
    static WhpxStatus check();

    /// Launches an elevated PowerShell/DISM command (via UAC) to enable
    /// Windows Hypervisor Platform and set hypervisorlaunchtype to auto.
    /// Returns true if the UAC elevation request was accepted and launched.
    static bool requestEnableWhpxElevated(QString* errorOut = nullptr);

    /// Opens Windows Optional Features dialog (optionalfeatures.exe).
    static bool openWindowsFeaturesDialog();
};

} // namespace qemubox
