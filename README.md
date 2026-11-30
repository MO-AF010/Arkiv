<div align="center">
  <img src="Assets/png/arkiv-256.png" alt="Arkiv Logo" width="110" height="110" />
  <h1>Arkiv</h1>
  <p><strong>Ultra-Fast, Native C++ Cross-Platform Archive Manager with Atomic Writes & Multi-Layer Security Shield</strong></p>
  <p><kbd>Release v1.5.1</kbd> &nbsp; <kbd>C++17</kbd> &nbsp; <kbd>Windows آ· Linux آ· macOS</kbd> &nbsp; <kbd>14 Languages آ· Arabic RTL</kbd> &nbsp; <kbd>Zero Ads</kbd></p>
  <p>
    <a href="https://github.com"><strong>Download Latest Installer</strong></a> â€¢
    <a href="#modular-architecture">Architecture</a> â€¢
    <a href="#building-from-source">Build from Source</a> â€¢
    <a href="CONTRIBUTING.md">Contributing</a> â€¢
    <a href="README.ar.md">ط§ظ„ظ†ط³ط®ط© ط§ظ„ط¹ط±ط¨ظٹط©</a>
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
| **Languages & RTL** | **Multi** | Multi | Multi |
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

- **`main.cpp`** â€” Application entry point, DPI awareness & CLI argument routing
- **`Arkiv.h` / `Arkiv.cpp`** â€” Main tabbed workspace (Extract, Compress, Preview, Hash, Settings)
- **`ArkivTheme.h`** â€” Dark/Light theme palettes, DWM styling & 14-language localization tables
- **`ArkivControls.h`** â€” Custom GPU-friendly `FlatButton`, vector icons & owner-drawn controls
- **`ArkivDialogs.h`** â€” Custom RTL-aware message boxes & multi-archive naming dialogs
- **`ArkivQuickJob.h`** â€” Lightweight background progress window for Explorer context-menu jobs
- **`ArkivGuard.h`** â€” Security shield (MotW propagation, Zip-Slip & Zip-Bomb protection)
- **`AdaptiveEngine.h` / `ZstdEngine.h` / `EngineUpdater.h`** â€” Compression engines & atomic updater
- **`ArkivShell.cpp`** â€” Windows 11 `IExplorerCommand` shell extension DLL

## Building from Source

```powershell
cmake --preset x64-release
cmake --build --preset x64-release
```

To build the complete Windows installer (`ArkivSetup.exe`):

```powershell
powershell -ExecutionPolicy Bypass -File .\Build-Installer.ps1
```

## Contributing & Security

- Read [CONTRIBUTING.md](CONTRIBUTING.md) for guidelines on submitting Pull Requests.
- Review [SECURITY.md](SECURITY.md) for security policy and reporting.
- Licensed under [LICENSE](LICENSE) | Third-party notices in [ATTRIBUTION.md](ATTRIBUTION.md).
