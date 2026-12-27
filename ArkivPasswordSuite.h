#pragma once

#include <wx/wx.h>
#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/textfile.h>
#include <wx/gauge.h>
#include <wx/radiobut.h>
#include <wx/base64.h>
#include <vector>
#include <string>
#include <atomic>
#include <thread>
#include <functional>

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#include <dwmapi.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace ArkivSecurity {

    // 1. Local Encrypted Password Vault using Windows DPAPI (CryptProtectData)
    class PasswordVault {
    public:
        static wxString GetVaultPath() {
            wxString dir = wxStandardPaths::Get().GetUserLocalDataDir();
            if (!wxDirExists(dir)) wxFileName::Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
            return dir + wxFILE_SEP_PATH + "ArkivVault.dat";
        }

        static bool SavePasswordForArchive(const wxString& archiveName, const wxString& plainPass) {
            if (archiveName.IsEmpty() || plainPass.IsEmpty()) return false;
#ifdef _WIN32
            wxScopedCharBuffer utf8 = plainPass.ToUTF8();
            DATA_BLOB inBlob{ static_cast<DWORD>(utf8.length()), reinterpret_cast<BYTE*>(const_cast<char*>(utf8.data())) };
            DATA_BLOB outBlob{ 0, nullptr };
            if (!CryptProtectData(&inBlob, L"ArkivVault", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
                return false;
            }
            wxString b64 = wxBase64Encode(outBlob.pbData, outBlob.cbData);
            SecureZeroMemory(outBlob.pbData, outBlob.cbData);
            LocalFree(outBlob.pbData);

            wxFileConfig cfg("Arkiv", "Arkiv", GetVaultPath(), wxEmptyString, wxCONFIG_USE_LOCAL_FILE);
            cfg.Write("Vault/" + wxFileName(archiveName).GetFullName().Lower(), b64);
            return cfg.Flush();
#else
            (void)archiveName; (void)plainPass;
            return false;
#endif
        }

        static wxString LoadPasswordForArchive(const wxString& archiveName) {
            if (archiveName.IsEmpty()) return wxEmptyString;
#ifdef _WIN32
            wxFileConfig cfg("Arkiv", "Arkiv", GetVaultPath(), wxEmptyString, wxCONFIG_USE_LOCAL_FILE);
            wxString b64 = cfg.Read("Vault/" + wxFileName(archiveName).GetFullName().Lower(), "");
            if (b64.IsEmpty()) return wxEmptyString;

            wxMemoryBuffer decoded = wxBase64Decode(b64);
            if (decoded.IsEmpty()) return wxEmptyString;

            DATA_BLOB inBlob{ static_cast<DWORD>(decoded.GetDataLen()), static_cast<BYTE*>(decoded.GetData()) };
            DATA_BLOB outBlob{ 0, nullptr };
            if (!CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
                return wxEmptyString;
            }
            wxString result = wxString::FromUTF8(reinterpret_cast<const char*>(outBlob.pbData), outBlob.cbData);
            SecureZeroMemory(outBlob.pbData, outBlob.cbData);
            LocalFree(outBlob.pbData);
            return result;
#else
            (void)archiveName;
            return wxEmptyString;
#endif
        }
    };

    // 2. Smart Password Recovery Dialog (Pattern Attack + Custom Wordlist + Memory Test)
    class PasswordRecoveryDialog : public wxDialog {
    public:
        PasswordRecoveryDialog(wxWindow* parent, const wxString& archivePath, const wxString& sevenZipExe,
            bool isDark, bool isRTL, std::function<wxString(const char*, const char*)> trFn)
            : wxDialog(parent, wxID_ANY, trFn("أداة استعادة كلمة المرور الذكية", "Smart Password Recovery Suite"),
                wxDefaultPosition, wxSize(520, 410), wxDEFAULT_DIALOG_STYLE),
            m_arcPath(archivePath), m_7zExe(sevenZipExe), m_tr(std::move(trFn)) {

            wxColour bgCol = isDark ? wxColour(24, 26, 31) : wxColour(246, 248, 252);
            wxColour txtCol = isDark ? wxColour(240, 243, 248) : wxColour(25, 30, 38);
            wxColour subCol = isDark ? wxColour(155, 163, 175) : wxColour(95, 105, 120);

            SetBackgroundColour(bgCol);
            SetLayoutDirection(isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
#ifdef _WIN32
            if (GetHWND()) {
                BOOL darkVal = isDark ? TRUE : FALSE;
                DwmSetWindowAttribute((HWND)GetHWND(), 20, &darkVal, sizeof(darkVal));
            }
#endif

            auto* root = new wxBoxSizer(wxVERTICAL);

            auto* lblArc = new wxStaticText(this, wxID_ANY,
                m_tr("الأرشيف: ", "Archive: ") + wxFileName(archivePath).GetFullName(),
                wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
            lblArc->SetForegroundColour(txtCol);
            wxFont bFont = lblArc->GetFont(); bFont.SetWeight(wxFONTWEIGHT_BOLD);
            lblArc->SetFont(bFont);

            m_rbPattern = new wxRadioButton(this, wxID_ANY,
                m_tr("1. النمط الهجين الذكي (بادئة + أرقام 0000-9999 + لاحقة)", "1. Smart Pattern (Prefix + Digits 0000-9999 + Suffix)"),
                wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
            m_rbPattern->SetForegroundColour(txtCol);
            m_rbPattern->SetValue(true);

            auto* patRow = new wxBoxSizer(wxHORIZONTAL);
            m_txtPrefix = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(140, 30));
            m_txtPrefix->SetHint(m_tr("البادئة (مثل Pass)", "Prefix (e.g. Pass)"));
            m_txtDigits = new wxTextCtrl(this, wxID_ANY, "4", wxDefaultPosition, wxSize(60, 30));
            m_txtSuffix = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(140, 30));
            m_txtSuffix->SetHint(m_tr("اللاحقة (مثل !)", "Suffix (e.g. !)"));
            patRow->Add(m_txtPrefix, 1, wxRIGHT, 6);
            patRow->Add(new wxStaticText(this, wxID_ANY, m_tr("خانات:", "Digits:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
            patRow->Add(m_txtDigits, 0, wxRIGHT, 6);
            patRow->Add(m_txtSuffix, 1);

            m_rbWordlist = new wxRadioButton(this, wxID_ANY,
                m_tr("2. قائمة احتمالات مخصصة (Wordlist .txt + تنويعات ذكية)", "2. Custom Wordlist (.txt + Smart Mutations)"));
            m_rbWordlist->SetForegroundColour(txtCol);

            auto* wlRow = new wxBoxSizer(wxHORIZONTAL);
            m_txtWordlist = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 30));
            m_txtWordlist->SetHint(m_tr("اختر ملف wordlist.txt...", "Select wordlist.txt..."));
            auto* btnBrowseWl = new wxButton(this, wxID_ANY, m_tr("تصفح...", "Browse..."), wxDefaultPosition, wxSize(90, 30));
            wlRow->Add(m_txtWordlist, 1, wxRIGHT, 6);
            wlRow->Add(btnBrowseWl, 0);

            m_lblStatus = new wxStaticText(this, wxID_ANY, m_tr("جاهز لبدء الفحص السريع في الذاكرة.", "Ready to start fast in-memory testing."));
            m_lblStatus->SetForegroundColour(subCol);

            m_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(-1, 14), wxGA_HORIZONTAL | wxGA_SMOOTH);

            auto* btnRow = new wxBoxSizer(wxHORIZONTAL);
            m_btnStart = new wxButton(this, wxID_ANY, m_tr("بدء الاستعادة", "Start Recovery"), wxDefaultPosition, wxSize(130, 34));
            m_btnStop = new wxButton(this, wxID_ANY, m_tr("إيقاف", "Stop"), wxDefaultPosition, wxSize(90, 34));
            m_btnStop->Disable();
            auto* btnClose = new wxButton(this, wxID_CANCEL, m_tr("إغلاق", "Close"), wxDefaultPosition, wxSize(90, 34));

            btnRow->Add(m_btnStart, 0, wxRIGHT, 8);
            btnRow->Add(m_btnStop, 0);
            btnRow->AddStretchSpacer(1);
            btnRow->Add(btnClose, 0);

            root->Add(lblArc, 0, wxEXPAND | wxALL, 14);
            root->Add(m_rbPattern, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
            root->Add(patRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
            root->Add(m_rbWordlist, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
            root->Add(wlRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
            root->Add(m_lblStatus, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
            root->Add(m_gauge, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
            root->Add(btnRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);

            SetSizerAndFit(root);
            CentreOnParent();

            btnBrowseWl->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
                wxFileDialog fd(this, m_tr("اختر ملف قائمة الكلمات", "Select Wordlist File"), "", "",
                    "Text files (*.txt)|*.txt|All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
                if (fd.ShowModal() == wxID_OK) {
                    m_rbWordlist->SetValue(true);
                    m_txtWordlist->SetValue(fd.GetPath());
                }
                });

            m_btnStart->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { StartRecovery(); });
            m_btnStop->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { m_stopRequested.store(true); });
            Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
                m_stopRequested.store(true);
                e.Skip();
                });
        }

        ~PasswordRecoveryDialog() override {
            m_stopRequested.store(true);
        }

        wxString GetRecoveredPassword() const { return m_foundPassword; }

    private:
        bool TestCandidatePassword(const wxString& candidate) {
            wxString cmd = "\"" + m_7zExe + "\" t \"" + m_arcPath + "\" \"-p" + candidate + "\" -y";
            long rc = wxExecute(cmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
            return (rc == 0);
        }

        void StartRecovery() {
            if (m_running.exchange(true)) return;
            m_stopRequested.store(false);
            m_btnStart->Disable();
            m_btnStop->Enable();

            std::vector<wxString> candidates;
            if (m_rbPattern->GetValue()) {
                wxString prefix = m_txtPrefix->GetValue();
                wxString suffix = m_txtSuffix->GetValue();
                long digits = 4;
                m_txtDigits->GetValue().ToLong(&digits);
                digits = std::clamp<long>(digits, 1, 5);

                long maxNum = 1;
                for (long d = 0; d < digits; ++d) maxNum *= 10;
                candidates.reserve(static_cast<size_t>(maxNum));
                for (long n = 0; n < maxNum; ++n) {
                    candidates.push_back(prefix + wxString::Format("%0*ld", static_cast<int>(digits), n) + suffix);
                }
            }
            else {
                wxString wlPath = m_txtWordlist->GetValue().Trim();
                if (!wxFileExists(wlPath)) {
                    m_running.store(false);
                    m_btnStart->Enable();
                    m_btnStop->Disable();
                    wxMessageBox(m_tr("يرجى اختيار ملف قائمة كلمات صحيح.", "Please select a valid wordlist file."), "Arkiv", wxICON_WARNING, this);
                    return;
                }
                wxTextFile tf;
                if (tf.Open(wlPath)) {
                    for (size_t i = 0; i < tf.GetLineCount(); ++i) {
                        wxString w = tf.GetLine(i).Trim();
                        if (w.IsEmpty()) continue;
                        candidates.push_back(w);
                        wxString cap = w;
                        cap[0] = wxToupper(cap[0]);
                        if (cap != w) candidates.push_back(cap);
                        candidates.push_back(w + "123");
                        candidates.push_back(w + "!");
                        candidates.push_back(w + "@");
                    }
                    tf.Close();
                }
            }

            std::thread([this, candidates = std::move(candidates)]() {
                const size_t total = candidates.size();
                wxString matched;
                for (size_t i = 0; i < total; ++i) {
                    if (m_stopRequested.load()) break;
                    if (TestCandidatePassword(candidates[i])) {
                        matched = candidates[i];
                        break;
                    }
                    if (i % 10 == 0 || i + 1 == total) {
                        int pct = total > 0 ? static_cast<int>(((i + 1) * 100) / total) : 100;
                        wxString status = wxString::Format(m_tr("جاري الاختبار (%zu / %zu)...", "Testing (%zu / %zu)..."), i + 1, total);
                        wxTheApp->CallAfter([this, pct, status]() {
                            if (m_gauge) m_gauge->SetValue(pct);
                            if (m_lblStatus) m_lblStatus->SetLabel(status);
                            });
                    }
                }

                wxTheApp->CallAfter([this, matched]() {
                    m_running.store(false);
                    if (m_btnStart) m_btnStart->Enable();
                    if (m_btnStop) m_btnStop->Disable();
                    if (!matched.IsEmpty()) {
                        m_foundPassword = matched;
                        if (m_gauge) m_gauge->SetValue(100);
                        if (m_lblStatus) m_lblStatus->SetLabel(m_tr("تم العثور على كلمة المرور بنجاح!", "Password recovered successfully!"));
                        wxMessageBox(m_tr("تمت استعادة كلمة المرور بنجاح:\n\n", "Password recovered successfully:\n\n") + matched,
                            "Arkiv Password Suite", wxICON_INFORMATION, this);
                        EndModal(wxID_OK);
                    }
                    else if (m_lblStatus) {
                        m_lblStatus->SetLabel(m_tr("انتهى الفحص دون تطابق.", "Search finished with no match."));
                    }
                    });
                }).detach();
        }

        wxString m_arcPath;
        wxString m_7zExe;
        std::function<wxString(const char*, const char*)> m_tr;
        wxRadioButton* m_rbPattern = nullptr;
        wxRadioButton* m_rbWordlist = nullptr;
        wxTextCtrl* m_txtPrefix = nullptr;
        wxTextCtrl* m_txtDigits = nullptr;
        wxTextCtrl* m_txtSuffix = nullptr;
        wxTextCtrl* m_txtWordlist = nullptr;
        wxStaticText* m_lblStatus = nullptr;
        wxGauge* m_gauge = nullptr;
        wxButton* m_btnStart = nullptr;
        wxButton* m_btnStop = nullptr;
        std::atomic_bool m_running{ false };
        std::atomic_bool m_stopRequested{ false };
        wxString m_foundPassword;
    };

} // namespace ArkivSecurity

