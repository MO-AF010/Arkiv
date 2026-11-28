# Security Policy - Arkiv

* **Atomic Staging & Commit**: Writes archives to .arkiv.tmp and verifies integrity before committing.
* **100% Post-Compression Audit**: Automatically runs 7z integrity check before source deletion.
* **Memory & Clipboard Hardening**: Wipes passwords via SecureZeroMemory and clears clipboard after 30s.
* **Verified Engine Updates**: Fetches only stable /releases/latest from mcmilk/7-Zip-zstd with atomic rollback.

Report issues at: https://github.com/MO-AF010/Arkiv/issues

