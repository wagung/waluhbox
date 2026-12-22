#include "core/WhpxChecker.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#endif

namespace qemubox {

#ifdef _WIN32
namespace {

// Official WinHvPlatform.h ABI definitions so both MSVC and MinGW-w64 compile cleanly
// without needing the Windows SDK WinHvPlatform.lib import library.
constexpr std::uint32_t kWHvCapabilityCodeHypervisorPresent = 0x00000000;

using WHvGetCapabilityFn = HRESULT(WINAPI*)(
    std::uint32_t CapabilityCode,
    void* CapabilityBuffer,
    std::uint32_t CapabilityBufferSizeInBytes,
    std::uint32_t* WrittenSizeInBytes
);

} // namespace
#endif

WhpxStatus WhpxChecker::check() {
    WhpxStatus status;

#ifndef _WIN32
    status.isSupportedOs = false;
    status.ready = false;
    status.summary = QStringLiteral("Sistem operasi bukan Windows.");
    status.details = QStringLiteral("QEMU/WHPX (Windows Hypervisor Platform) hanya tersedia pada Windows 10/11 64-bit.");
    return status;
#else
    status.isSupportedOs = true;

    // 1. Check hardware virtualization firmware flag (VT-x / AMD-V)
    status.virtFirmwareEnabled = (IsProcessorFeaturePresent(PF_VIRT_FIRMWARE_ENABLED) != 0);

    // 2. Dynamically load WinHvPlatform.dll
    HMODULE hWhp = LoadLibraryW(L"WinHvPlatform.dll");
    if (!hWhp) {
        status.dllLoaded = false;
        status.hypervisorPresent = false;
        status.ready = false;
        status.summary = QStringLiteral("Windows Hypervisor Platform (WHPX) tidak terpasang.");
        status.details = QStringLiteral(
            "Library sistem WinHvPlatform.dll tidak ditemukan. Fitur opsional "
            "\"Windows Hypervisor Platform\" belum diaktifkan pada Windows ini.");
        status.remediationSteps = {
            QStringLiteral("Klik tombol \"Aktifkan Windows Hypervisor (Admin)\" untuk mengaktifkan fitur HypervisorPlatform secara otomatis."),
            QStringLiteral("Atau buka \"Turn Windows features on or off\" dan centang \"Windows Hypervisor Platform\"."),
            QStringLiteral("Pastikan virtualisasi CPU (Intel VT-x / AMD-V) aktif di BIOS/UEFI."),
            QStringLiteral("Restart komputer Anda setelah fitur diaktifkan.")
        };
        return status;
    }

    status.dllLoaded = true;

    auto pWHvGetCapability = reinterpret_cast<WHvGetCapabilityFn>(
        reinterpret_cast<void*>(GetProcAddress(hWhp, "WHvGetCapability")));

    if (!pWHvGetCapability) {
        FreeLibrary(hWhp);
        status.hypervisorPresent = false;
        status.ready = false;
        status.summary = QStringLiteral("API WHvGetCapability tidak ditemukan di WinHvPlatform.dll.");
        status.details = QStringLiteral(
            "Versi Windows Anda mungkin terlalu lama atau komponen Windows Hypervisor Platform rusak.");
        status.remediationSteps = {
            QStringLiteral("Pastikan Anda menggunakan Windows 10 versi 1803+ atau Windows 11."),
            QStringLiteral("Jalankan perintah perbaikan sistem: sfc /scannow dan aktifkan kembali HypervisorPlatform.")
        };
        return status;
    }

    BOOL hypervisorPresent = FALSE;
    std::uint32_t writtenSize = 0;
    const HRESULT hr = pWHvGetCapability(
        kWHvCapabilityCodeHypervisorPresent,
        &hypervisorPresent,
        sizeof(hypervisorPresent),
        &writtenSize);

    FreeLibrary(hWhp);

    if (FAILED(hr) || !hypervisorPresent) {
        status.hypervisorPresent = false;
        status.ready = false;
        status.summary = QStringLiteral("Windows Hypervisor tidak aktif saat ini.");

        if (!status.virtFirmwareEnabled) {
            status.details = QStringLiteral(
                "WinHvPlatform.dll ditemukan, tetapi Hypervisor tidak aktif dan virtualisasi hardware "
                "(Intel VT-x / AMD-V) terdeteksi NONAKTIF di firmware BIOS/UEFI, atau hypervisorlaunchtype mati.");
        } else {
            status.details = QStringLiteral(
                "WinHvPlatform.dll ditemukan, tetapi Windows Hypervisor belum berjalan "
                "(HRESULT=0x%1). Kemungkinan fitur baru saja diaktifkan dan perlu restart, "
                "atau konfigurasi boot bcdedit hypervisorlaunchtype sedang 'off'.")
                .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        }

        status.remediationSteps = {
            QStringLiteral("Klik \"Aktifkan Windows Hypervisor (Admin)\" untuk mengaktifkan fitur & mengatur bcdedit hypervisorlaunchtype auto."),
            QStringLiteral("Pastikan Intel VT-x / AMD-V (SVM Mode) diaktifkan di BIOS/UEFI."),
            QStringLiteral("Restart Windows agar hypervisor dimuat saat boot.")
        };
        return status;
    }

    // Success!
    status.hypervisorPresent = true;
    status.ready = true;
    status.summary = QStringLiteral("Windows Hypervisor Platform (WHPX) Aktif & Siap.");
    status.details = QStringLiteral(
        "WinHvPlatform.dll dimuat dengan sukses dan WHvGetCapability melaporkan HypervisorPresent = TRUE. "
        "Akselerasi hardware QEMU (-accel whpx) siap digunakan.");
    return status;
#endif
}

bool WhpxChecker::requestEnableWhpxElevated(QString* errorOut) {
#ifdef _WIN32
    // Run elevated PowerShell script that enables HypervisorPlatform via DISM and sets bcdedit hypervisorlaunchtype auto
    const wchar_t* params =
        L"-NoExit -ExecutionPolicy Bypass -Command \""
        L"Write-Host '=== Mengaktifkan Windows Hypervisor Platform (WHPX) ===' -ForegroundColor Cyan; "
        L"dism.exe /Online /Enable-Feature /FeatureName:HypervisorPlatform /All /NoRestart; "
        L"bcdedit /set hypervisorlaunchtype auto; "
        L"Write-Host ''; "
        L"Write-Host 'Selesai! Silakan RESTART komputer Anda agar WHPX aktif.' -ForegroundColor Green; "
        L"Pause\"";

    HINSTANCE result = ShellExecuteW(
        nullptr,
        L"runas",
        L"powershell.exe",
        params,
        nullptr,
        SW_SHOWNORMAL);

    const auto code = reinterpret_cast<INT_PTR>(result);
    if (code <= 32) {
        if (errorOut) {
            if (code == ERROR_CANCELLED) {
                *errorOut = QStringLiteral("Permintaan hak akses Administrator (UAC) dibatalkan oleh pengguna.");
            } else {
                *errorOut = QStringLiteral("Gagal menjalankan perintah elevasi Administrator (kode: %1).").arg(code);
            }
        }
        return false;
    }
    return true;
#else
    if (errorOut) {
        *errorOut = QStringLiteral("Aktivasi WHPX hanya didukung pada sistem operasi Windows.");
    }
    return false;
#endif
}

bool WhpxChecker::openWindowsFeaturesDialog() {
#ifdef _WIN32
    HINSTANCE result = ShellExecuteW(
        nullptr,
        L"open",
        L"optionalfeatures.exe",
        nullptr,
        nullptr,
        SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
#else
    return false;
#endif
}

} // namespace qemubox
