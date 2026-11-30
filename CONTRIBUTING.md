# Contributing to Arkiv
Thank you for your interest in improving **Arkiv**! We welcome bug fixes, UI/RTL refinements, performance improvements, and platform enhancements.

## Module Boundaries
- **`ArkivControls.h` & `ArkivTheme.h`**: Custom drawing, color palettes, and DWM window attributes. Test in both **Dark** and **Light** themes.
- **`ArkivDialogs.h`**: Dialogs and multi-archive naming. Test in both **LTR (English)** and **RTL (Arabic)** modes.
- **`ArkivQuickJob.h` & `ArkivShell.cpp`**: Windows 11 Explorer integration. Verify both single-item and multi-item selections.
- **`ArkivGuard.h` & Engines**: Keep strict bounds checking, safe path normalization, and `/W4 /permissive- /guard:cf` compatibility.

## Submitting a Pull Request
1. **Fork** the repository and create a branch from `main` (e.g., `fix/rtl-dialog-alignment`).
2. **Build** in `Release` mode with `/W4` enabled and zero new warnings.
3. **Test** your changes in both Dark and Light themes.
4. **Open a Pull Request** with a clear description and screenshots if UI-related.
