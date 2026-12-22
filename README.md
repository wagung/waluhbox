# WaluhBox — QEMU/WHPX Desktop Virtualization Manager

<p align="center">
  <img src="resources/waluhbox.png" alt="WaluhBox Logo" width="120" />
</p>

<p align="center">
  <strong>Aplikasi Desktop Manager Windows bergaya VirtualBox untuk membungkus QEMU/WHPX berbasis Qt 6 / C++20 dengan protokol komunikasi QMP.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Version-v1.0.0-0b5cab?style=flat-square" alt="Version v1.0.0" />
  <img src="https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D6?style=flat-square&logo=windows" alt="Windows" />
  <img src="https://img.shields.io/badge/Framework-Qt%206%20%2F%20C%2B%2B20-41CD52?style=flat-square&logo=qt" alt="Qt6 C++20" />
  <img src="https://img.shields.io/badge/Hypervisor-QEMU%20%2F%20WHPX-FF6600?style=flat-square" alt="QEMU WHPX" />
  <img src="https://img.shields.io/badge/Protocol-QMP%20%26%20RFB%2FVNC-1D6FD8?style=flat-square" alt="QMP" />
  <img src="https://img.shields.io/badge/License-GPLv3-blue?style=flat-square&logo=gnu" alt="GNU GPLv3 License" />
</p>

---

## Fitur Utama

- **Deteksi & Penegakan Wajib Windows Hypervisor Platform (WHPX)**
  - Memeriksa `WinHvPlatform.dll` → `WHvGetCapability(WHvCapabilityCodeHypervisorPresent)` dan `IsProcessorFeaturePresent(PF_VIRT_FIRMWARE_ENABLED)` secara native saat aplikasi dimulai dan sebelum VM dijalankan.
  - Memblokir eksekusi VM bila WHPX tidak aktif, serta menyediakan tombol 1-klik **Aktifkan Windows Hypervisor (Admin)** (UAC `dism` + `bcdedit`) dan pintasan ke `optionalfeatures.exe`.
- **Antarmuka Bergaya VirtualBox (Qt 6 Widgets)**
  - Tampilan *Fusion Light* yang konsisten dan bebas konflik Windows 11 Dark Mode.
  - **Live VM Preview** di panel kanan atas tab *Details* menggunakan perintah QMP `screendump`.
  - **Wizard Pembuatan VM (`New`)** dengan pemilihan bertingkat **Type (OS)** → **Version / Distro** (Windows, Linux, BSD, Other), auto-deteksi dari nama/ISO, dan preset hardware otomatis.
- **Komunikasi Penuh Protokol QMP (`QmpClient`)**
  - Klien TCP JSON-line asinkron dengan negosiasi otomatis `qmp_capabilities`, kontrol VM (`stop`, `cont`, `system_reset`, `system_powerdown`, `quit`), event real-time, serta tab **QMP Console** interaktif dengan riwayat `TX`/`RX`.
- **Built-in VM Console (`VmConsoleWindow`) + Record Video & Screenshot**
  - Klien RFB 3.8 / VNC bawaan (mouse, keyboard, `Ctrl+Alt+Del`, auto-resize *DesktopSize*).
  - **Record Video (gaya VMware Workstation 6)**: format bawaan **`.mp4` (H.264 native Windows Media Foundation)**, **`.avi` (Motion JPEG Open-Source built-in)**, serta **`.webm`**, **`.mkv`**, dan **`.ogv`** (via FFmpeg).
  - **Screenshot**: *Quick Screenshot* (`.png`) dan *Save Screenshot As...* (`.png`, `.jpg`, `.bmp`).
- **Import `.ova` & Migrasi VirtualBox / VMware Workstation**
  - Mendukung import **`.ova`** (ekstraksi `tar.exe` + parsing XML `.ovf`), **VirtualBox (`.vbox`, `.vdi`)**, **VMware Workstation (`.vmx`, `.vmdk`)**, dan **Hyper-V (`.vhd`, `.vhdx`)** dengan konversi otomatis ke `.qcow2` menggunakan `qemu-img`.
- **Multi-NIC, Bridged Adapter & Live Network Hot-Plug via QMP**
  - Mendukung lebih dari satu adapter jaringan (`net0`, `net1`, ...) dengan mode **NAT (`user`)**, **Bridged Adapter (`tap` via TAP-Windows + pintasan `ncpa.cpl`)**, **Internal Network (LAN Multicast)**, dan **Not Attached**.
  - Pengaturan jaringan tetap dapat diubah **secara LIVE saat VM berjalan** (hot-add/remove adapter & putus-sambung kabel via QMP `netdev_add`, `device_add`, `device_del`, `netdev_del`, `set_link`).

---

## Struktur Proyek

```text
qemu-whpx-manager/
├── CMakeLists.txt
├── build.ps1
├── LICENSE
├── README.md
├── CONTRIBUTING.md
├── .github/
│   ├── workflows/build-windows.yml
│   └── ISSUE_TEMPLATE/
├── resources/
│   ├── app.rc
│   ├── resources.qrc
│   ├── waluhbox.png
│   └── waluhbox.ico
├── src/
│   ├── main.cpp
│   ├── core/
│   │   ├── WhpxChecker.{h,cpp}      # Deteksi native WinHvPlatform.dll + UAC DISM
│   │   ├── VmConfig.{h,cpp}         # Konfigurasi VM, Multi-NIC, & builder argumen QEMU
│   │   ├── QmpClient.{h,cpp}        # Klien QMP JSON asinkron (control, screendump, netdev)
│   │   ├── VmInstance.{h,cpp}       # Siklus hidup QEMU, QMP sync, live preview & hot-plug
│   │   ├── VmManager.{h,cpp}        # Manajemen VM, persistensi JSON, & guard WHPX
│   │   ├── VmVideoRecorder.{h,cpp}  # Perekam video MP4 (Media Foundation), AVI, & FFmpeg
│   │   ├── VmImporter.{h,cpp}       # Parser .ova/.vbox/.vmx & konverter qemu-img
│   │   └── NetworkHelper.{h,cpp}    # Enumerasi adapter host/TAP Windows & ncpa.cpl
│   └── ui/
│       ├── Theme.h                  # Tema Fusion Light bergaya VirtualBox
│       ├── MainWindow.{h,cpp}       # Jendela utama WaluhBox Manager
│       ├── WhpxWarningDialog.{h,cpp}# Peringatan & aktivasi wajib WHPX
│       ├── NewVmDialog.{h,cpp}      # Wizard VM baru (OS Family + Distro + QCOW2)
│       ├── ImportVmDialog.{h,cpp}   # Dialog Import .ova & Migrasi VirtualBox/VMware
│       ├── VmSettingsDialog.{h,cpp} # Pengaturan VM (Multi-NIC & Live Network Mode)
│       ├── PreferencesDialog.{h,cpp}# Pengaturan path QEMU & folder penyimpanan VM
│       ├── QmpConsoleWidget.{h,cpp} # Konsol interaktif QMP JSON
│       ├── VmPreviewWidget.{h,cpp}  # Panel Preview VM live bergaya VirtualBox
│       └── VmConsoleWindow.{h,cpp}  # Jendela VM Console (VNC/RFB + Record + Screenshot)
└── tests/
    └── whpx_probe_test.cpp          # Uji mandiri Win32 WHPX probe
```

---

## Prasyarat & Cara Build (Windows)

### Prasyarat
- **Windows 10 (1803+) / Windows 11 64-bit** dengan **Windows Hypervisor Platform** aktif.
- **Qt 6** (`Core`, `Gui`, `Widgets`, `Network`) — MinGW 64-bit atau MSVC 2022.
- **CMake 3.21+** & **Ninja**.
- **QEMU untuk Windows 64-bit** ([qemu.weilnetz.de/w64](https://qemu.weilnetz.de/w64/)).

### Kompilasi

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -QtPrefix "C:\Qt\6.12.1\mingw_64"
```

Atau secara manual dengan CMake:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:\Qt\6.12.1\mingw_64"
cmake --build build --config Release
```

### Menempatkan QEMU Portabel (Opsional)
Letakkan binary QEMU (`qemu-system-x86_64.exe`, `qemu-img.exe`, beserta DLL-nya) di dalam folder `build\qemu\` tepat di sebelah `WaluhBox.exe`. WaluhBox akan otomatis mendeteksi QEMU portabel tersebut tanpa konfigurasi manual.

---

## Pengembang & Lisensi

- **Situs**: [Planetkode.com](https://planetkode.com)
- **Pengembang**: Wahyu Agung S (`wagungs@gmail.com`)
- **Lisensi**: Dirilis di bawah lisensi [GNU General Public License v3.0 (GPLv3)](LICENSE).
