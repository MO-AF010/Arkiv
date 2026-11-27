using System;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Media;
using Microsoft.Win32;

namespace ArkivSetupUI
{
    /// <summary>
    /// Follows the Windows theme (light / dark, live) and exposes the Windows display language.
    /// </summary>
    public static class SystemTheme
    {
        // ---------- Language ----------

        /// <summary>Windows display language, e.g. "ar", "en", "fr".</summary>
        public static string LanguageCode => CultureInfo.InstalledUICulture.TwoLetterISOLanguageName;

        public static bool IsRtl => CultureInfo.InstalledUICulture.TextInfo.IsRightToLeft;

        /// <summary>
        /// Index of the combo item that matches the Windows language.
        /// Matches by Tag / text == language code ("ar"), or by native name ("العربية", "English").
        /// Falls back to English, then to 0.
        /// </summary>
        public static int FindLanguageIndex(ComboBox combo)
        {
            string code = LanguageCode;
            string native = CultureInfo.InstalledUICulture.NativeName;
            string nativeLang = CultureInfo.InstalledUICulture.Parent.NativeName;
            int english = -1;

            for (int i = 0; i < combo.Items.Count; i++)
            {
                object item = combo.Items[i];
                string tag = (item as FrameworkElement)?.Tag?.ToString() ?? "";
                string text = item is ContentControl cc ? cc.Content?.ToString() ?? "" : item?.ToString() ?? "";

                if (tag.Equals(code, StringComparison.OrdinalIgnoreCase) ||
                    text.Equals(code, StringComparison.OrdinalIgnoreCase) ||
                    (tag.Length > 2 && tag.StartsWith(code + "-", StringComparison.OrdinalIgnoreCase)))
                    return i;

                if (text.Length > 0 &&
                    (native.StartsWith(text, StringComparison.OrdinalIgnoreCase) ||
                     nativeLang.Equals(text, StringComparison.OrdinalIgnoreCase)))
                    return i;

                if (english < 0 &&
                    (tag.Equals("en", StringComparison.OrdinalIgnoreCase) ||
                     text.StartsWith("English", StringComparison.OrdinalIgnoreCase)))
                    english = i;
            }
            return english >= 0 ? english : 0;
        }

        // ---------- Theme ----------

        public static bool IsDark()
        {
            try
            {
                using var key = Registry.CurrentUser.OpenSubKey(
                    @"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
                return key?.GetValue("AppsUseLightTheme") is int v && v == 0;
            }
            catch { return false; }
        }

        /// <summary>Apply the current Windows theme and keep following it while the window is open.</summary>
        public static void Attach(Window w)
        {
            Apply(w);
            w.SourceInitialized += (s, e) => ApplyTitleBar(w, IsDark());

            UserPreferenceChangedEventHandler handler = (s, e) =>
            {
                if (e.Category == UserPreferenceCategory.General)
                    w.Dispatcher.Invoke(() => Apply(w));
            };
            SystemEvents.UserPreferenceChanged += handler;
            w.Closed += (s, e) => SystemEvents.UserPreferenceChanged -= handler;
        }

        public static void Apply(Window w)
        {
            bool dark = IsDark();
            if (dark)
            {
                SetBrush(w, "WindowBgBrush", "#131822");
                SetBrush(w, "BarBgBrush", "#0F131B");
                SetBrush(w, "BarBorderBrush", "#263042");
                SetBrush(w, "PrimaryTextBrush", "#FFFFFF");
                SetBrush(w, "SecondaryTextBrush", "#D6E0F0");
                SetBrush(w, "RibbonBrush1", "#223049");
                SetBrush(w, "RibbonBrush2", "#1B263B");
                SetBrush(w, "ComboBgBrush", "#1E2532");
                SetBrush(w, "ComboBorderBrush", "#364359");
                SetBrush(w, "PopupBgBrush", "#1A202C");
                SetBrush(w, "CancelBorderBrush", "#364359");
                w.Resources["CancelBgBrush"] = new LinearGradientBrush(
                    Hex("#252D3D"), Hex("#1A202C"), new Point(0, 0), new Point(0, 1));
                SetStop(w, "GsRight1", "#111620");
                SetStop(w, "GsRight2", "#171E2C");
                SetStop(w, "GsRight3", "#10151F");
            }
            else
            {
                SetBrush(w, "WindowBgBrush", "#EAF0FF");
                SetBrush(w, "BarBgBrush", "#F6F8FF");
                SetBrush(w, "BarBorderBrush", "#A9B8D5");
                SetBrush(w, "PrimaryTextBrush", "#071B45");
                SetBrush(w, "SecondaryTextBrush", "#142C57");
                SetBrush(w, "RibbonBrush1", "#FFFFFF");
                SetBrush(w, "RibbonBrush2", "#C9DBFF");
                SetBrush(w, "ComboBgBrush", "#F8FAFF");
                SetBrush(w, "ComboBorderBrush", "#9EAFD0");
                SetBrush(w, "PopupBgBrush", "#FFFFFF");
                SetBrush(w, "CancelBorderBrush", "#9EAFD0");
                w.Resources["CancelBgBrush"] = new LinearGradientBrush(
                    Hex("#FFFFFF"), Hex("#E8EDFA"), new Point(0, 0), new Point(0, 1));
                SetStop(w, "GsRight1", "#DFE6F8");
                SetStop(w, "GsRight2", "#FAFBFF");
                SetStop(w, "GsRight3", "#E5EBF8");
            }
            ApplyTitleBar(w, dark);
        }

        // ---------- Helpers ----------

        private static Color Hex(string s) => (Color)ColorConverter.ConvertFromString(s);

        private static void SetBrush(Window w, string key, string hex)
            => w.Resources[key] = new SolidColorBrush(Hex(hex));

        private static void SetStop(Window w, string name, string hex)
        {
            if (w.FindName(name) is GradientStop gs) gs.Color = Hex(hex);
        }

        [DllImport("dwmapi.dll")]
        private static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int value, int size);

        /// <summary>Makes the native title bar follow dark / light mode.</summary>
        private static void ApplyTitleBar(Window w, bool dark)
        {
            IntPtr hwnd = new WindowInteropHelper(w).Handle;
            if (hwnd == IntPtr.Zero) return;
            int v = dark ? 1 : 0;
            if (DwmSetWindowAttribute(hwnd, 20, ref v, sizeof(int)) != 0)
                DwmSetWindowAttribute(hwnd, 19, ref v, sizeof(int));
        }
    }
}
