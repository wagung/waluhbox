# Contributing to WaluhBox

Terima kasih telah tertarik berkontribusi pada **WaluhBox**!

## Alur Kontribusi

1. **Fork** repositori ini dan buat branch baru dari `main`:
   ```bash
   git checkout -b feat/nama-fitur
   ```
2. Pastikan kode C++20 mengikuti gaya proyek:
   - Kompilasi bersih tanpa warning (`-Wall -Wextra -Wpedantic` pada MinGW atau `/W4` pada MSVC).
   - Pisahkan logika inti (`src/core/`) dari komponen antarmuka Qt (`src/ui/`).
   - Jangan menyertakan file binary (`build/`, `*.exe`, `*.dll`, `*.qcow2`) ke dalam commit.
3. Uji kompilasi menggunakan:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\build.ps1 -QtPrefix "C:\Qt\6.12.1\mingw_64"
   ```
4. Buat **Pull Request** dengan deskripsi jelas mengenai perubahan dan hasil pengujian Anda.
