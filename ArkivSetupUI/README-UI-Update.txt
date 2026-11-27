Arkiv Setup UI refresh

Modified:
- MainWindow.xaml: refreshed, larger installer layout and visual identity.
- SystemTheme.cs: stronger light/dark palettes and uses Windows installed UI culture for language matching.

Preserved:
- MainWindow.xaml.cs installer execution, language selection persistence, embedded installer extraction and launching logic.
- App.xaml, project settings and manifest.

Automatic language behavior:
- Initial language detection uses the Windows installed UI culture.
- A previously saved LangIndex in HKCU\Software\Arkiv continues to take precedence, preserving the user's explicit choice.
- The language ComboBox remains available for manual selection.

Theme:
- Theme continues to follow the Windows AppsUseLightTheme setting.

Integration:
- Replace the files in your existing ArkivSetupUI folder with these files.
- This archive does not contain the parent project's Assets folder or installer payload; the project file still references those existing paths.
- Build/publish verification could not be performed in this environment (the .NET SDK is unavailable here).
