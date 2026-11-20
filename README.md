# Arkiv â€” Modern Cross-Platform Archive Manager

**Arkiv** is a fast, lightweight, native C++ archive manager built with **wxWidgets** and powered by **7-Zip**, designed for **Windows**, **macOS**, and **Linux**.

---

## Key Features

- **Wide Format Support:**
  - **Extract (30+ formats):** `7Z`, `ZIP`, `RAR`, `ISO`, `TAR`, `GZ`, `BZ2`, `XZ`, `WIM`, `CAB`, `ARJ`, `ZST`, `LZMA`, `RPM`, `DEB`, `DMG`, `VHD`, `VHDX`, `IMG`, and multi-volume archives (`.001`, `.part1.rar`).
  - **Compress (9 profiles):** `7Z (Ultra / Fast)`, `ZIP (Standard / Ultra)`, `WIM`, `TAR`, `GZIP`, `BZIP2`, and `XZ`.
- **Multi-Volume (Split) Archives:** Split large archives into custom MB volumes and automatically merge parts during extraction.
- **Enterprise Security:**
  - **AES-256 Encryption** with header encryption (`-mhe=on` for 7Z) and built-in strong password generator.
  - **Built-in SHA-256 File Checksum Tool** with real-time progress.
- **Native OS Integration:**
  - **Windows 11 & 10:** Native modern Explorer context menu (`ArkivShell.dll` sparse MSIX package), native system file icons, dark/light title bars, and drag-and-drop.
  - **macOS & Linux:** Native `.app` bundle, `.desktop` file associations, and `hicolor` system icons.
- **Multilingual & RTL Ready:** Full support for **8 languages** (including native Right-to-Left Arabic UI) and automatic Dark/Light themes.

---

## Build & Packaging Instructions

### 1. Windows (Visual Studio / CMake + Inno Setup)

**Prerequisites:**
- Visual Studio 2022 (C++ Desktop workload) + `vcpkg` (`wxwidgets:x64-windows-static`)
- Windows 10/11 SDK (`makeappx.exe` & `signtool.exe`)
- [Inno Setup 6.3+](https://jrsoftware.org)

**Steps:**
1. Configure and build the `x64-release` preset:
   ```powershell
   cmake --preset x64-release
   cmake --build --preset x64-release
   ```
2. Pack and sign the Windows 11 Explorer context-menu package:
   ```powershell
   .\Build-ShellPackage.ps1
   ```
3. Compile **`Arkiv.iss`** using **Inno Setup Compiler** to generate:
   `installer\ArkivSetup-1.1.0.exe`

---

### 2. Linux (Ubuntu / Debian)

**Prerequisites:**
```bash
sudo apt update
sudo apt install -y build-essential cmake libwxgtk3.2-dev 7zip dpkg-dev
```

**Build `.deb` Package:**
```bash
chmod +x packaging/linux/build-linux.sh
./packaging/linux/build-linux.sh
```
Output package: `installer/arkiv_1.1.0_amd64.deb`

---

### 3. macOS (Apple Silicon & Intel)

**Prerequisites:**
```bash
brew install cmake wxwidgets sevenzip
```

**Build `.app` & `.dmg` Installer:**
```bash
chmod +x packaging/macos/build-macos.sh
./packaging/macos/build-macos.sh
```
Output image: `installer/Arkiv-1.1.0.dmg`

---

## Project Structure

```text
Arkiv/
â”œâ”€â”€ Arkiv.cpp                 # Main cross-platform wxWidgets application
â”œâ”€â”€ Arkiv.h                   # Application declarations
â”œâ”€â”€ ArkivFormats.h            # Shared archive extensions & multi-volume parser
â”œâ”€â”€ Arkiv.rc                  # Windows application resources & icon
â”œâ”€â”€ ArkivShell.cpp / .def     # Windows 11 IExplorerCommand shell extension
â”œâ”€â”€ AppxManifest.xml          # Windows 11 sparse package manifest
â”œâ”€â”€ Build-ShellPackage.ps1    # MSIX packaging & signing script
â”œâ”€â”€ Arkiv.iss                 # Inno Setup Windows installer script
â”œâ”€â”€ CMakeLists.txt            # Cross-platform CMake build configuration
â”œâ”€â”€ Assets/                   # Icons (ico, icns, png, hicolor) & 7z engine
â””â”€â”€ packaging/
    â”œâ”€â”€ linux/                # arkiv.desktop & .deb build script
    â””â”€â”€ macos/                # .dmg build script
```
