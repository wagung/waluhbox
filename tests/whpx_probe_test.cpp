// Standalone native Win32 test verifying the exact WinHvPlatform.dll + WHvGetCapability
// ABI used by qemubox::WhpxChecker without requiring Qt headers.
#include <windows.h>
#include <cstdint>
#include <iostream>

namespace {
constexpr std::uint32_t kWHvCapabilityCodeHypervisorPresent = 0x00000000;

using WHvGetCapabilityFn = HRESULT(WINAPI*)(
    std::uint32_t CapabilityCode,
    void* CapabilityBuffer,
    std::uint32_t CapabilityBufferSizeInBytes,
    std::uint32_t* WrittenSizeInBytes
);
}

int main() {
    const bool virtFirmware = (IsProcessorFeaturePresent(PF_VIRT_FIRMWARE_ENABLED) != 0);
    std::cout << "Hardware Virtualization (PF_VIRT_FIRMWARE_ENABLED): " << (virtFirmware ? "TRUE" : "FALSE") << "\n";

    HMODULE hWhp = LoadLibraryW(L"WinHvPlatform.dll");
    if (!hWhp) {
        std::cout << "WinHvPlatform.dll: NOT FOUND (WHPX optional feature not installed)\n";
        std::cout << "WHPX Ready: FALSE\n";
        return 0;
    }

    std::cout << "WinHvPlatform.dll: LOADED\n";
    auto pWHvGetCapability = reinterpret_cast<WHvGetCapabilityFn>(
        reinterpret_cast<void*>(GetProcAddress(hWhp, "WHvGetCapability")));

    if (!pWHvGetCapability) {
        std::cout << "WHvGetCapability: NOT FOUND\n";
        FreeLibrary(hWhp);
        return 1;
    }

    BOOL hypervisorPresent = FALSE;
    std::uint32_t writtenSize = 0;
    const HRESULT hr = pWHvGetCapability(
        kWHvCapabilityCodeHypervisorPresent,
        &hypervisorPresent,
        sizeof(hypervisorPresent),
        &writtenSize);

    FreeLibrary(hWhp);

    std::cout << "WHvGetCapability HRESULT: 0x" << std::hex << static_cast<unsigned long>(hr) << std::dec << "\n";
    std::cout << "HypervisorPresent: " << (hypervisorPresent ? "TRUE" : "FALSE") << "\n";
    std::cout << "WHPX Ready: " << ((SUCCEEDED(hr) && hypervisorPresent) ? "TRUE" : "FALSE") << "\n";
    return 0;
}
