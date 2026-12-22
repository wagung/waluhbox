param(
    [string]$Version = "1.0.0",
    [switch]$IncludeQemu = $true
)

$ErrorActionPreference = "Stop"

$root = $PSScriptRoot
$buildDir = Join-Path $root "build"
$stageDir = Join-Path $root "build_installer_stage"
$outDir = Join-Path $root "installer_output"

if (-not (Test-Path (Join-Path $buildDir "WaluhBox.exe"))) {
    Write-Error "WaluhBox.exe tidak ditemukan di $buildDir. Jalankan build.ps1 terlebih dahulu."
    exit 1
}

# Locate Inno Setup Compiler (ISCC.exe)
$iscc = Get-Command iscc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
if (-not $iscc) {
    $candidates = @(
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
    )
    foreach ($c in $candidates) {
        if (Test-Path $c) { $iscc = $c; break }
    }
}
if (-not $iscc) {
    Write-Error "Inno Setup 6 (ISCC.exe) tidak ditemukan. Install dengan: winget install -e --id JRSoftware.InnoSetup"
    exit 1
}

Write-Host "Using Inno Setup Compiler: $iscc" -ForegroundColor Cyan
Write-Host "Staging WaluhBox + Qt6 runtime..." -ForegroundColor Cyan

if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# 1. Copy WaluhBox.exe, Qt6 & MinGW DLLs, and Qt plugins
Copy-Item (Join-Path $buildDir "WaluhBox.exe") $stageDir
Copy-Item (Join-Path $buildDir "*.dll") $stageDir
foreach ($dir in @('generic','iconengines','imageformats','networkinformation','platforms','styles','tls')) {
    $srcSub = Join-Path $buildDir $dir
    if (Test-Path $srcSub) {
        Copy-Item -Recurse $srcSub (Join-Path $stageDir $dir)
    }
}
Copy-Item (Join-Path $root "LICENSE"), (Join-Path $root "README.md") $stageDir

# 2. Bundle QEMU x86_64 runtime + DLLs + x86_64 firmware/share (excluding non-x86 architectures & docs)
$qemuSrc = Join-Path $buildDir "qemu"
if ($IncludeQemu -and (Test-Path (Join-Path $qemuSrc "qemu-system-x86_64.exe"))) {
    Write-Host "Staging QEMU x86_64 runtime + DLLs + firmware..." -ForegroundColor Cyan
    $qemuDst = Join-Path $stageDir "qemu"
    New-Item -ItemType Directory -Force -Path $qemuDst | Out-Null

    Copy-Item (Join-Path $qemuSrc "qemu-system-x86_64.exe") $qemuDst
    Copy-Item (Join-Path $qemuSrc "qemu-img.exe") $qemuDst
    if (Test-Path (Join-Path $qemuSrc "qemu-edid.exe")) {
        Copy-Item (Join-Path $qemuSrc "qemu-edid.exe") $qemuDst
    }
    Copy-Item (Join-Path $qemuSrc "*.dll") $qemuDst

    $shareSrc = Join-Path $qemuSrc "share"
    if (Test-Path $shareSrc) {
        $shareDst = Join-Path $qemuDst "share"
        New-Item -ItemType Directory -Force -Path $shareDst | Out-Null
        $excludeNames = @(
            'doc', 'man',
            'edk2-aarch64-code.fd', 'edk2-aarch64-vars.fd',
            'edk2-arm-code.fd', 'edk2-arm-vars.fd',
            'edk2-riscv64-code.fd', 'edk2-riscv64-vars.fd',
            'edk2-loongarch64-code.fd', 'edk2-loongarch64-vars.fd',
            'skiboot.lid', 'slof.bin', 'openbios-sparc64', 'openbios-sparc32', 'openbios-ppc'
        )
        Get-ChildItem $shareSrc | Where-Object { $excludeNames -notcontains $_.Name } | ForEach-Object {
            Copy-Item -Recurse $_.FullName (Join-Path $shareDst $_.Name)
        }
    }
} else {
    Write-Warning "Folder build\qemu tidak ditemukan; installer akan dibuat tanpa QEMU bundle."
}

# 3. Compile Inno Setup Installer
Write-Host "Compiling WaluhBox-Setup-v$Version-x64.exe (LZMA2 compression)..." -ForegroundColor Cyan
& $iscc "/DMyAppVersion=$Version" "/DStageDir=$stageDir" "/DOutputDir=$outDir" (Join-Path $root "installer\WaluhBox.iss")
if ($LASTEXITCODE -ne 0) {
    Write-Error "Inno Setup gagal (exit code $LASTEXITCODE)."
    exit $LASTEXITCODE
}

# Cleanup staging folder
Remove-Item -Recurse -Force $stageDir

$setupExe = Join-Path $outDir "WaluhBox-Setup-v$Version-x64.exe"
$sizeMb = [math]::Round((Get-Item $setupExe).Length / 1MB, 2)
Write-Host "`nInstaller selesai dibuat: $setupExe ($sizeMb MB)" -ForegroundColor Green
