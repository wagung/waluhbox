param(
    [string]$QtPrefix = "",
    [string]$BuildType = "Release"
)

$ErrorActionPreference = "Stop"

# Auto-detect Qt6 installation if not specified
if (-not $QtPrefix) {
    $candidates = @(
        "C:\Qt\6.*\mingw_64",
        "C:\Qt\6.*\msvc2022_64",
        "C:\Qt\6.*\msvc2019_64",
        "C:\msys64\ucrt64",
        "C:\msys64\mingw64"
    )
    foreach ($pattern in $candidates) {
        $found = Get-Item $pattern -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | Select-Object -First 1
        if ($found) {
            $QtPrefix = $found.FullName
            break
        }
    }
}

if (-not $QtPrefix) {
    Write-Error "Qt6 tidak ditemukan secara otomatis. Jalankan ulang dengan parameter: .\build.ps1 -QtPrefix 'C:\Qt\6.7.2\mingw_64'"
    exit 1
}

if (-not (Test-Path $QtPrefix)) {
    Write-Error "Folder Qt6 tidak ditemukan di: $QtPrefix. Pastikan Qt 6 sudah terpasang dan path benar."
    exit 1
}

Write-Host "Using Qt6 prefix: $QtPrefix" -ForegroundColor Cyan

$buildDir = Join-Path $PSScriptRoot "build"
cmake -S $PSScriptRoot -B $buildDir -G Ninja `
    "-DCMAKE_BUILD_TYPE=$BuildType" `
    "-DCMAKE_PREFIX_PATH=$QtPrefix"
if ($LASTEXITCODE -ne 0) {
    Write-Error "CMake configure gagal (exit code $LASTEXITCODE)."
    exit $LASTEXITCODE
}

cmake --build $buildDir --config $BuildType
if ($LASTEXITCODE -ne 0) {
    Write-Error "Kompilasi gagal (exit code $LASTEXITCODE)."
    exit $LASTEXITCODE
}

Write-Host "`nBuild selesai! Binary berada di: $buildDir\WaluhBox.exe" -ForegroundColor Green
