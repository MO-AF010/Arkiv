using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using Microsoft.Win32;

namespace ArkivSetupUI
{
    public partial class MainWindow : Window
    {
        private record LangItem(string Name, string Desc, string LangLabel, string InstallBtn, string CancelBtn, string InstallingTxt, bool IsRtl);

        private readonly LangItem[] _langs = new[]
        {
            new LangItem("العربية", "أداة فائقة السرعة وخفيفة لإدارة وضغط وفك ضغط الملفات (7Z, ZIP, RAR, ISO) مع تشفير AES-256 ومعاينة فورية.", "لغة البرنامج:", "تثبيت الآن", "إلغاء", "جاري التثبيت...", true),
            new LangItem("English", "Ultra-fast, lightweight archive manager supporting 7Z, ZIP, RAR, ISO with AES-256 encryption and instant preview.", "Language:", "Install Now", "Cancel", "Installing...", false),
            new LangItem("Français", "Gestionnaire d'archives ultra-rapide et léger (7Z, ZIP, RAR, ISO) avec chiffrement AES-256 et aperçu instantané.", "Langue :", "Installer", "Annuler", "Installation...", false),
            new LangItem("Español", "Gestor de archivos ultrarrápido y ligero (7Z, ZIP, RAR, ISO) con cifrado AES-256 y vista previa instantánea.", "Idioma:", "Instalar ahora", "Cancelar", "Instalando...", false),
            new LangItem("Deutsch", "Ultraschneller, leichter Archivmanager (7Z, ZIP, RAR, ISO) mit AES-256-Verschlüsselung und Sofortvorschau.", "Sprache:", "Jetzt installieren", "Abbrechen", "Wird installiert...", false),
            new LangItem("Türkçe", "AES-256 şifreleme ve anında önizleme destekli ultra hızlı ve hafif arşiv yöneticisi (7Z, ZIP, RAR, ISO).", "Dil:", "Şimdi Kur", "İptal", "Yükleniyor...", false),
            new LangItem("Русский", "Сверхбыстрый и лёгкий архиватор (7Z, ZIP, RAR, ISO) с шифрованием AES-256 и мгновенным предпросмотром.", "Язык:", "Установить", "Отмена", "Установка...", false),
            new LangItem("中文 (简体)", "超快速轻量级压缩包管理器，支持 7Z、ZIP、RAR、ISO、AES-256 加密及即时预览。", "语言:", "立即安装", "取消", "正在安装...", false),
            new LangItem("Português", "Gerenciador de arquivos ultrarrápido e leve (7Z, ZIP, RAR, ISO) com criptografia AES-256 e prévia instantânea.", "Idioma:", "Instalar agora", "Cancelar", "Instalando...", false),
            new LangItem("Italiano", "Gestore di archivi ultraveloce e leggero (7Z, ZIP, RAR, ISO) con crittografia AES-256 e anteprima istantanea.", "Lingua:", "Installa ora", "Annulla", "Installazione...", false),
            new LangItem("日本語", "AES-256暗号化と即時プレビューを備えた超高速・軽量アーカイバ（7Z, ZIP, RAR, ISO対応）。", "言語:", "今すぐインストール", "キャンセル", "インストール中...", false),
            new LangItem("한국어", "AES-256 암호화 및 즉시 미리보기를 지원하는 초고속 경량 아카이브 관리자(7Z, ZIP, RAR, ISO).", "언어:", "지금 설치", "취소", "설치 중...", false),
            new LangItem("हिन्दी", "AES-256 एन्क्रिप्शन और त्वरित पूर्वावलोकन के साथ अति-तीव्र और हल्का आर्काइव प्रबंधक (7Z, ZIP, RAR, ISO)।", "भाषा:", "अभी इंस्टॉल करें", "रद्द करें", "इंस्टॉल हो रहा है...", false),
            new LangItem("Bahasa Indonesia", "Pengelola arsip ultra-cepat dan ringan (7Z, ZIP, RAR, ISO) dengan enkripsi AES-256 dan pratinjau instan.", "Bahasa:", "Instal Sekarang", "Batal", "Menginstal...", false)
        };

        private bool _isInstalling;

        public MainWindow()
        {
            InitializeComponent();
            SystemTheme.Attach(this);

            foreach (var l in _langs)
                CmbLang.Items.Add(l.Name);

            ContentPanel.FlowDirection = SystemTheme.IsRtl ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;

            int initialIdx = SystemTheme.FindLanguageIndex(CmbLang);
            using (var key = Registry.CurrentUser.OpenSubKey(@"Software\Arkiv"))
            {
                if (key?.GetValue("LangIndex") is int saved && saved >= 0 && saved < _langs.Length)
                    initialIdx = saved;
            }
            CmbLang.SelectedIndex = initialIdx;
        }

        private void CmbLang_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            int idx = CmbLang.SelectedIndex;
            if (idx < 0 || idx >= _langs.Length) return;

            var L = _langs[idx];
            TxtDesc.Text = L.Desc;
            TxtLangLabel.Text = L.LangLabel;
            TxtInstallBtn.Text = L.InstallBtn;
            BtnCancel.Content = L.CancelBtn;
            ContentPanel.FlowDirection = L.IsRtl ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;
        }

        private void BtnClose_Click(object sender, RoutedEventArgs e)
        {
            if (!_isInstalling) Close();
        }

        private async void BtnInstall_Click(object sender, RoutedEventArgs e)
        {
            if (_isInstalling) return;

            int idx = Math.Clamp(CmbLang.SelectedIndex, 0, _langs.Length - 1);
            var L = _langs[idx];

            _isInstalling = true;
            BtnInstall.IsEnabled = false;
            BtnCancel.IsEnabled = false;
            CmbLang.IsEnabled = false;
            PrgInstall.Visibility = Visibility.Visible;
            TxtStatus.Text = L.InstallingTxt;
            TxtStatus.Visibility = Visibility.Visible;

            string? tempSetup = null;
            try
            {
                using (var key = Registry.CurrentUser.CreateSubKey(@"Software\Arkiv"))
                    key?.SetValue("LangIndex", idx, RegistryValueKind.DWord);

                string cfgDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Arkiv");
                Directory.CreateDirectory(cfgDir);
                File.WriteAllText(Path.Combine(cfgDir, "lang.cfg"), idx.ToString(CultureInfo.InvariantCulture));

                using Stream? res = Assembly.GetExecutingAssembly().GetManifestResourceStream("ArkivSetupUI.ArkivSetupCore.exe")
                                 ?? Assembly.GetExecutingAssembly().GetManifestResourceStream("ArkivSetup.ArkivSetupCore.exe");
                if (res == null)
                    throw new FileNotFoundException("Embedded installer resource (ArkivSetupCore.exe) was not found.");

                tempSetup = Path.Combine(Path.GetTempPath(), $"ArkivSetupCore_{Guid.NewGuid():N}.exe");
                await using (var fs = File.Create(tempSetup))
                    await res.CopyToAsync(fs);

                int exitCode = await Task.Run(() =>
                {
                    var psi = new ProcessStartInfo(tempSetup, "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART")
                    {
                        UseShellExecute = true
                    };
                    using var proc = Process.Start(psi);
                    proc?.WaitForExit();
                    return proc?.ExitCode ?? 0;
                });

                if (exitCode != 0)
                    throw new InvalidOperationException($"Setup exited with code: {exitCode}");

                string installedExe = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "Arkiv", "Arkiv.exe");
                if (File.Exists(installedExe))
                    Process.Start(new ProcessStartInfo(installedExe) { UseShellExecute = true });

                Close();
            }
            catch (Exception ex)
            {
                MessageBox.Show(ex.Message, "Arkiv Setup", MessageBoxButton.OK, MessageBoxImage.Error);
                _isInstalling = false;
                BtnInstall.IsEnabled = true;
                BtnCancel.IsEnabled = true;
                CmbLang.IsEnabled = true;
                PrgInstall.Visibility = Visibility.Collapsed;
                TxtStatus.Visibility = Visibility.Collapsed;
            }
            finally
            {
                if (!string.IsNullOrWhiteSpace(tempSetup))
                {
                    try { File.Delete(tempSetup); } catch { }
                }
            }
        }
    }
}
