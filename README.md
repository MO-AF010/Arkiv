<div align="center">
  <img src="Assets/linux/hicolor/256x256/apps/arkiv.png" alt="Arkiv Logo" width="110" height="110" />
  <h1>Arkiv</h1>
  <p><strong>Ultra-Fast, Native C++ Cross-Platform Archive Manager with Atomic Writes &amp; Multi-Layer Security Shield</strong></p>
  <p><kbd>Release v1.8.0</kbd> &nbsp; <kbd>C++17</kbd> &nbsp; <kbd>Windows · Linux · macOS</kbd> &nbsp; <kbd>14 Languages · Arabic RTL</kbd> &nbsp; <kbd>Zero Ads</kbd></p>
  <p>
    <a href="https://github.com/MO-AF010/Arkiv/actions/workflows/ci.yml"><img src="https://github.com/MO-AF010/Arkiv/actions/workflows/ci.yml/badge.svg" alt="Arkiv CI" /></a>
    <a href="https://github.com/MO-AF010/Arkiv/releases/latest"><kbd>Latest Release: v1.8.0</kbd></a>
    <a href="https://mo-af010.github.io/Arkiv/"><kbd>Official Website</kbd></a>
  </p>
  <p>
    <a href="https://github.com/MO-AF010/Arkiv/releases/latest"><strong>Download Latest Installer</strong></a> &bull;
    <a href="https://mo-af010.github.io/Arkiv/">Website</a> &bull;
    <a href="#modular-architecture">Architecture</a> &bull;
    <a href="#building-from-source">Build from Source</a> &bull;
    <a href="CONTRIBUTING.md">Contributing</a> &bull;
    <a href="README.ar.md">النسخة العربية</a>
  </p>
</div>


---

## Why Arkiv?

**Arkiv** is engineered in native C++17 and **wxWidgets**, powered by **7-Zip-zstd**. Unlike bloated Electron wrappers or ad-supported archivers, Arkiv delivers near-zero idle RAM usage, crash-safe atomic file operations, and built-in defenses against modern archive exploits.








### Feature Comparison

| Feature | Arkiv | WinRAR | 7-Zip |
| :--- | :---: | :---: | :---: |
| **Price & Ads** | **100% Free, Zero Ads** | Paid / Nag | Free |






| **Cross-Platform GUI** | **Windows, Linux, macOS** | Windows Only | Windows / CLI |
| **Languages & RTL** | **14 Languages (Native Arabic RTL)** | Multi | Multi |
| **Atomic Crash-Safe Writes** | **Yes (`.arkiv.tmp` staging)** | No | No |
| **100% Auto Integrity Audit** | **Yes (Automatic post-write)** | Manual | Manual |




| **Smart Archive Repair** | **Yes (`.arkrec` parity + Salvage)** | Partial | No |
| **Extraction Security Shield** | **MotW + Zip-Slip + Zip-Bomb** | Partial | No |
| **Zstd Turbo Compression** | **Built-in (`-t7z` / `-tzip` / `.zst`)** | No | Fork Only |



| **Secure Wipe & RAM Zeroing** | **Yes (`SecureZeroMemory`)** | Partial | No |
| **Multi-Hash Verifier** | **SHA-256 + MD5 + CRC32** | No | Partial |




---

## Modular Architecture




Arkiv follows a clean separation-of-concerns design so contributors can work independently on UI, dialogs, security, or shell integration without risking regressions:




- **main.cpp** — Application entry point, DPI awareness & CLI argument routing
- **Arkiv.h / Arkiv.cpp** — Main tabbed workspace (Extract, Compress, Preview, Hash, Settings)


- **ArkivTheme.h** — Dark/Light theme palettes, DWM styling & 14-language localization tables
- **ArkivControls.h** — Custom GPU-friendly FlatButton, vector icons & owner-drawn controls


- **ArkivDialogs.h** — Custom RTL-aware message boxes & multi-archive naming dialogs
- **ArkivQuickJob.h** — Lightweight background progress window for Explorer context-menu jobs


- **ArkivGuard.h** — Security shield (MotW propagation, Zip-Slip & Zip-Bomb protection)
- **AdaptiveEngine.h / ZstdEngine.h / EngineUpdater.h** — Compression engines & atomic updater


- **ArkivShell.cpp** — Windows 11 IExplorerCommand shell extension DLL



## Building from Source



```powershell
cmake --preset x64-release


cmake --build --preset x64-release
```



To build the complete Windows installer (`ArkivSetup-1.8.0.exe`):



```powershell


powershell -ExecutionPolicy Bypass -File .\Build-Installer.ps1
```



## Contributing & Security



- Read [CONTRIBUTING.md](CONTRIBUTING.md) for guidelines on submitting Pull Requests.


- Review [SECURITY.md](SECURITY.md) for security policy and reporting.
- Licensed under [LICENSE](LICENSE) | Third-part
y notices in [ATTRIBUTION.md](ATTRIBUTION.md).

### What's New in v1.8.0

- **In-Place Archive Editing:** Drag & drop files directly onto the preview pane to add them to open archives, or press `Delete` to remove selected items.
- **Nested Archive Browsing:** Double-click archives inside an open archive to browse them seamlessly inside Arkiv.
- **In-Archive Live Search & Mutual Format Converter:** Real-time filtering and batch conversion across `7Z`, `7Z+Zstd`, `ZIP`, `TAR.ZST`, `TAR`, and `WIM`.
- **Windows Long Path Support (`>260` chars) & Security Refinements:** Automatic `\\?\` extended-length path handling, stricter `SecureZeroMemory` password wiping, and cleaner Windows 11 context menu labels.

## What's New in v1.8.0

- **In-Archive Live Search:** Instant real-time file and extension filtering inside large archives without extracting.
- **Mutual Archive Format Converter:** Batch convert archives between 7Z, 7Z+Zstd, ZIP, TAR.ZST, TAR, and WIM with integrity verification and optional secure wipe.
