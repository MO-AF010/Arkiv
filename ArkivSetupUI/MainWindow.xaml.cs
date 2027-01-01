using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using Microsoft.Win32;

namespace ArkivSetupUI
{
    public partial class MainWindow : Window
    {
        private record LangItem(
            string Name,
            string Desc,
            string LangLabel,
            string DefaultAppLabel,
            string LaunchAppLabel,
            string InstallBtn,
            string CancelBtn,
            string InstallingTxt,
            bool IsRtl);

        private readonly LangItem[] _langs = new[]
        {
            new LangItem("العربية", "أداة فائقة السرعة وخفيفة لإدارة وضغط وفك ضغط الملفات (7Z, ZIP, RAR, ISO) مع تشفير AES-256 ومعاينة فورية.", "لغة البرنامج:", "تعيين Arkiv كتطبيق افتراضي للملفات المضغوطة", "تشغيل Arkiv بعد التثبيت", "تثبيت الآن", "إلغاء", "جاري التثبيت...", true),
            new LangItem("English", "Ultra-fast, lightweight archive manager supporting 7Z, ZIP, RAR, ISO with AES-256 encryption and instant preview.", "Language:", "Set Arkiv as default app for archive files", "Launch Arkiv after installation", "Install Now", "Cancel", "Installing...", false),
            new LangItem("Français", "Gestionnaire d'archives ultra-rapide et léger (7Z, ZIP, RAR, ISO) avec chiffrement AES-256 et aperçu instantané.", "Langue :", "Définir Arkiv par défaut pour les archives", "Lancer Arkiv après l'installation", "Installer", "Annuler", "Installation...", false),
            new LangItem("Español", "Gestor de archivos ultrarrápido y ligero (7Z, ZIP, RAR, ISO) con cifrado AES-256 y vista previa instantánea.", "Idioma:", "Establecer Arkiv como predeterminado", "Ejecutar Arkiv después de instalar", "Instalar ahora", "Cancelar", "Instalando...", false),
            new LangItem("Deutsch", "Ultraschneller, leichter Archivmanager (7Z, ZIP, RAR, ISO) mit AES-256-Verschlüsselung und Sofortvorschau.", "Sprache:", "Arkiv als Standard-App festlegen", "Arkiv nach der Installation starten", "Jetzt installieren", "Abbrechen", "Wird installiert...", false),
            new LangItem("Türkçe", "AES-256 şifreleme ve anında önizleme destekli ultra hızlı ve hafif arşiv yöneticisi (7Z, ZIP, RAR, ISO).", "Dil:", "Arkiv'i varsayılan uygulama yap", "Kurulumdan sonra Arkiv'i başlat", "Şimdi Kur", "İptal", "Yükleniyor...", false),
            new LangItem("Русский", "Сверхбыстрый и лёгкий архиватор (7Z, ZIP, RAR, ISO) с шифрованием AES-256 и мгновенным предпросмотром.", "Язык:", "Назначить Arkiv приложением по умолчанию", "Запустить Arkiv после установки", "Установить", "Отмена", "Установка...", false),
            new LangItem("中文 (简体)", "超快速轻量级压缩包管理器，支持 7Z、ZIP、RAR、ISO、AES-256 加密及即时预览。", "语言:", "将 Arkiv 设为默认压缩软件", "安装完成后启动 Arkiv", "立即安装", "取消", "正在安装...", false),
            new LangItem("Português", "Gerenciador de arquivos ultrarrápido e leve (7Z, ZIP, RAR, ISO) com criptografia AES-256 e prévia instantânea.", "Idioma:", "Definir Arkiv como aplicativo padrão", "Iniciar o Arkiv após a instalação", "Instalar agora", "Cancelar", "Instalando...", false),
            new LangItem("Italiano", "Gestore di archivi ultraveloce e leggero (7Z, ZIP, RAR, ISO) con crittografia AES-256 e anteprima istantanea.", "Lingua:", "Imposta Arkiv come app predefinita", "Avvia Arkiv al termine dell'installazione", "Installa ora", "Annulla", "Installazione...", false),
            new LangItem("日本語", "AES-256暗号化と即時プレビューを備えた超高速・軽量アーカイバ（7Z, ZIP, RAR, ISO対応）。", "言語:", "Arkiv を既定のアプリに設定する", "インストール後に Arkiv を起動する", "今すぐインストール", "キャンセル", "インストール中...", false),
            new LangItem("한국어", "AES-256 암호화 및 즉시 미리보기를 지원하는 초고속 경량 아카이브 관리자(7Z, ZIP, RAR, ISO).", "언어:", "Arkiv를 기본 앱으로 설정", "설치 후 Arkiv 실행", "지금 설치", "취소", "설치 중...", false),
            new LangItem("हिन्दी", "AES-256 एन्क्रिप्शन और त्वरित पूर्वावलोकन के साथ अति-तीव्र और हल्का आर्काइव प्रबंधक (7Z, ZIP, RAR, ISO)।", "भाषा:", "Arkiv को डिफ़ॉल्ट ऐप के रूप में सेट करें", "इंस्टॉलेशन के बाद Arkiv लॉन्च करें", "अभी इंस्टॉल करें", "रद्द करें", "इंस्टॉल हो रहा है...", false),
            new LangItem("Bahasa Indonesia", "Pengelola arsip ultra-cepat dan ringan (7Z, ZIP, RAR, ISO) dengan enkripsi AES-256 dan pratinjau instan.", "Bahasa:", "Jadikan Arkiv sebagai aplikasi default", "Jalankan Arkiv setelah instalasi", "Instal Sekarang", "Batal", "Menginstal...", false)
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
            ChkDefaultApp.Content = L.DefaultAppLabel;
            ChkLaunchApp.Content = L.LaunchAppLabel;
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
            bool setDefaultApp = ChkDefaultApp.IsChecked == true;
            bool launchAfterInstall = ChkLaunchApp.IsChecked == true;

            _isInstalling = true;
            BtnInstall.IsEnabled = false;
            BtnCancel.IsEnabled = false;
            CmbLang.IsEnabled = false;
            ChkDefaultApp.IsEnabled = false;
            ChkLaunchApp.IsEnabled = false;
            PrgInstall.Visibility = Visibility.Visible;
            TxtStatus.Text = L.InstallingTxt;
            TxtStatus.Visibility = Visibility.Visible;

            string? tempSetup = null;
            string? tempDir = null;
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

                // Extract into an administrator-only directory instead of the shared per-user temp folder.
                string protectedRoot = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "ArkivSetup");
                Directory.CreateDirectory(protectedRoot);
                tempDir = Path.Combine(protectedRoot, Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(tempDir);
                RestrictDirectoryToAdmins(tempDir);
                tempSetup = Path.Combine(tempDir, "ArkivSetupCore.exe");

                string expectedHash;
                await using (var fs = new FileStream(tempSetup, FileMode.CreateNew, FileAccess.Write, FileShare.None, 81920, useAsync: true))
                using (var sha = SHA256.Create())
                {
                    byte[] buffer = new byte[81920];
                    int read;
                    while ((read = await res.ReadAsync(buffer.AsMemory(0, buffer.Length))) > 0)
                    {
                        await fs.WriteAsync(buffer.AsMemory(0, read));
                        sha.TransformBlock(buffer, 0, read, null, 0);
                    }
                    sha.TransformFinalBlock(Array.Empty<byte>(), 0, 0);
                    expectedHash = Convert.ToHexString(sha.Hash ?? Array.Empty<byte>());
                }

                string actualHash;
                using (var verify = new FileStream(tempSetup, FileMode.Open, FileAccess.Read, FileShare.Read))
                using (var sha = SHA256.Create())
                {
                    actualHash = Convert.ToHexString(await sha.ComputeHashAsync(verify));
                }
                if (!CryptographicOperations.FixedTimeEquals(
                        Convert.FromHexString(expectedHash), Convert.FromHexString(actualHash)))
                {
                    throw new InvalidDataException("Installer integrity verification failed.");
                }

                string tasksArg = setDefaultApp
                    ? "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS=\"contextmenu,assoc\""
                    : "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS=\"contextmenu\"";

                int exitCode;
                // Keep the verified file open read-only (denying write/delete) while it runs.
                await using (var lockFs = new FileStream(tempSetup, FileMode.Open, FileAccess.Read, FileShare.Read))
                {
                    exitCode = await Task.Run(() =>
                    {
                        var psi = new ProcessStartInfo(tempSetup, tasksArg)
                        {
                            UseShellExecute = false
                        };
                        using var proc = Process.Start(psi)
                            ?? throw new InvalidOperationException("Failed to start the installer process.");
                        proc.WaitForExit();
                        return proc.ExitCode;
                    });
                }

                if (exitCode != 0)
                    throw new InvalidOperationException($"Setup exited with code: {exitCode}");

                if (setDefaultApp)
                {
                    // Associations were registered silently by the installer;
                    // just refresh the shell icon cache without opening Settings.
                    try
                    {
                        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSH, IntPtr.Zero, IntPtr.Zero);
                    }
                    catch
                    {
                        // Shell notification is best-effort.
                    }
                }

                if (launchAfterInstall)
                {
                    string installedExe = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "Arkiv", "Arkiv.exe");
                    if (File.Exists(installedExe))
                        Process.Start(new ProcessStartInfo(installedExe) { UseShellExecute = true });
                }

                Close();
            }
            catch (Exception ex)
            {
                MessageBox.Show(ex.Message, "Arkiv Setup", MessageBoxButton.OK, MessageBoxImage.Error);
                _isInstalling = false;
                BtnInstall.IsEnabled = true;
                BtnCancel.IsEnabled = true;
                CmbLang.IsEnabled = true;
                ChkDefaultApp.IsEnabled = true;
                ChkLaunchApp.IsEnabled = true;
                PrgInstall.Visibility = Visibility.Collapsed;
                TxtStatus.Visibility = Visibility.Collapsed;
            }
            finally
            {
                if (!string.IsNullOrWhiteSpace(tempDir))
                {
                    try { Directory.Delete(tempDir, true); } catch { }
                }
                else if (!string.IsNullOrWhiteSpace(tempSetup))
                {
                    try { File.Delete(tempSetup); } catch { }
                }
            }
        }

        private const int SHCNE_ASSOCCHANGED = 0x08000000;
        private const int SHCNF_IDLIST = 0x0000;
        private const int SHCNF_FLUSH = 0x1000;

        [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
        private static extern void SHChangeNotify(int wEventId, int uFlags, IntPtr dwItem1, IntPtr dwItem2);

        private static void RestrictDirectoryToAdmins(string path)
        {
            var dir = new DirectoryInfo(path);
            var security = new DirectorySecurity();
            security.SetAccessRuleProtection(true, false);

            var admins = new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid, null);
            var system = new SecurityIdentifier(WellKnownSidType.LocalSystemSid, null);
            var inherit = InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit;

            security.AddAccessRule(new FileSystemAccessRule(
                admins, FileSystemRights.FullControl, inherit, PropagationFlags.None, AccessControlType.Allow));
            security.AddAccessRule(new FileSystemAccessRule(
                system, FileSystemRights.FullControl, inherit, PropagationFlags.None, AccessControlType.Allow));

            dir.SetAccessControl(security);
        }
    }
}
