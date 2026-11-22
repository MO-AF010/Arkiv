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
        public static string LanguageCode => CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;

        public static bool IsRtl => CultureInfo.CurrentUICulture.TextInfo.IsRightToLeft;

        /// <summary>
        /// Index of the combo item that matches the Windows language.
        /// Matches by Tag / text == language code ("ar"), or by native name ("العربية", "English").
        /// Falls back to English, then to 0.
        /// </summary>
        public static int FindLanguageIndex(ComboBox combo)
        {
            string code = LanguageCode;
            string native = CultureInfo.CurrentUICulture.NativeName;       // "العربية (الأردن)"
            string nativeLang = CultureInfo.CurrentUICulture.Parent.NativeName; // "العربية"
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

            UserPreferenceChangedEventHandler handler = (s, e) =>
            {
                if (e.Category == UserPreferenceCategory.General)
                    w.Dispatcher.BeginInvoke(new Action(() => Apply(w)));
            };
            SystemEvents.UserPreferenceChanged += handler;
            w.Closed += (s, e) => SystemEvents.UserPreferenceChanged -= handler;

            w.SourceInitialized += (s, e) => ApplyTitleBar(w, IsDark());
        }

        public static void Apply(Window w)
        {
            bool dark = IsDark();

            // Brushes (all XAML uses DynamicResource, so the UI updates immediately)
            SetBrush(w, "WindowBgBrush", dark ? "#202633" : "#E9ECF8");
            SetBrush(w, "BarBgBrush", dark ? "#2B2B2B" : "#F1F3FB");
            SetBrush(w, "BarBorderBrush", dark ? "#3C4048" : "#B5C0D7");
            SetBrush(w, "PrimaryTextBrush", dark ? "#F5F7FB" : "#091532");
            SetBrush(w, "SecondaryTextBrush", dark ? "#C9D1DE" : "#1E293B");
            SetBrush(w, "ComboBgBrush", dark ? "#2F333B" : "#F4F5FE");
            SetBrush(w, "ComboBorderBrush", dark ? "#4B515D" : "#B5C0D7");
            SetBrush(w, "PopupBgBrush", dark ? "#2B2E35" : "#FFFFFF");
            SetBrush(w, "CancelBorderBrush", dark ? "#4B515D" : "#B5C0D7");
            w.Resources["CancelBgBrush"] = new LinearGradientBrush(
                Hex(dark ? "#3A3E46" : "#F0F2FC"),
                Hex(dark ? "#2F3239" : "#E6E9F7"),
                new Point(0, 0), new Point(0, 1));

            // Right-hand silky background
            SetStop(w, "GsRight1", dark ? "#1B2230" : "#E4E8F6");
            SetStop(w, "GsRight2", dark ? "#272F42" : "#F8F9FE");
            SetStop(w, "GsRight3", dark ? "#171D2A" : "#E6E9F7");
            SetStop(w, "GsRib1A", dark ? "#36435E" : "#FFFFFF");
            SetStop(w, "GsRib1B", dark ? "#1D2638" : "#D3DBF1");
            SetStop(w, "GsRib2A", dark ? "#2A3652" : "#CFD8F0");
            SetStop(w, "GsRib2B", dark ? "#3B4B6B" : "#FFFFFF");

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
            // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 20H1+ / Win11), 19 = older Win10 builds
            if (DwmSetWindowAttribute(hwnd, 20, ref v, sizeof(int)) != 0)
                DwmSetWindowAttribute(hwnd, 19, ref v, sizeof(int));
        }
    }
}
