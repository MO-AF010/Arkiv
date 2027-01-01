#pragma once
#include <wx/wx.h>
#include <wx/gauge.h>
#include <wx/config.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/textdlg.h>
#include <wx/regex.h>
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include "ArkivTheme.h"
#include "ArkivControls.h"
#include "ArkivDialogs.h"
#include "ArkivFormats.h"

struct SevenZipResult { unsigned long exitCode = 1; unsigned long launchError = 0; std::string output; };
wxString QuoteArg(const wxString& value);
bool IsArabicUi();
wxString TrimTrailingSlash(wxString path);
wxString Utf8OrRaw(const std::string& raw);
bool LooksLikePasswordError(const wxString& text);
wxString CleanOutputTail(const std::string& raw, size_t maxChars = 1500);
SevenZipResult RunSevenZipCapture(const wxString& appDir, const wxString& args, const std::function<void(int)>& onPercent, size_t maxOutput = 32768);

class ArkivQuickPasswordDialog : public wxDialog {
public:
    ArkivQuickPasswordDialog(wxWindow* parent, const wxString& msg, bool arabic)
        : wxDialog(parent, wxID_ANY, "Arkiv", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE) {
        if (arabic) SetLayoutDirection(wxLayout_RightToLeft);

        wxConfig qCfg("Arkiv");
        const bool qDark = qCfg.ReadBool("DarkTheme", true);
        const auto pal = arkiv::ThemePalette::Create(qDark);

        wxIcon appIcon;
        if (parent) appIcon = static_cast<wxTopLevelWindow*>(parent)->GetIcon();
        arkiv::ApplyWindowTheme(this, pal.bgDark, qDark, appIcon);

        const wxColour colInput = qDark ? wxColour(22, 27, 34) : wxColour(255, 255, 255);
        const wxColour colBtn = qDark ? wxColour(48, 54, 61) : wxColour(225, 228, 232);
        const wxColour colBlue(37, 99, 235);

        SetBackgroundColour(pal.bgDark);
        SetForegroundColour(pal.textWhite);

        auto* root = new wxBoxSizer(wxVERTICAL);

        auto* lbl = new wxStaticText(this, wxID_ANY, msg);
        lbl->SetForegroundColour(pal.textWhite);
        wxFont f = lbl->GetFont();
        f.SetPointSize(10);
        lbl->SetFont(f);
        root->Add(lbl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 18);

        auto* inputRow = new wxBoxSizer(wxHORIZONTAL);

        m_txtPass = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(240, 30), wxTE_PASSWORD | wxTE_PROCESS_ENTER);
        m_txtPass->SetBackgroundColour(colInput);
        m_txtPass->SetForegroundColour(pal.textWhite);

        m_txtVisible = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(240, 30), wxTE_PROCESS_ENTER);
        m_txtVisible->SetBackgroundColour(colInput);
        m_txtVisible->SetForegroundColour(pal.textWhite);
        m_txtVisible->Hide();

        auto* btnEye = new wxButton(this, wxID_ANY, L"\U0001F441", wxDefaultPosition, wxSize(36, 30), wxBORDER_NONE);
        btnEye->SetBackgroundColour(colBtn);
        btnEye->SetForegroundColour(pal.textWhite);
        btnEye->SetToolTip(arabic ? wxString(L"\u0625\u0638\u0647\u0627\u0631 / \u0625\u062E\u0641\u0627\u0621 \u0643\u0644\u0645\u0629 \u0627\u0644\u0645\u0631\u0648\u0631") : wxString("Show / Hide password"));

        inputRow->Add(m_txtPass, 1, wxALIGN_CENTER_VERTICAL);
        inputRow->Add(m_txtVisible, 1, wxALIGN_CENTER_VERTICAL);
        inputRow->AddSpacer(6);
        inputRow->Add(btnEye, 0, wxALIGN_CENTER_VERTICAL);
        root->Add(inputRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 14);

        auto* btnRow = new wxBoxSizer(wxHORIZONTAL);
        btnRow->AddStretchSpacer();

        auto* btnOk = new wxButton(this, wxID_OK, arabic ? wxString(L"\u0645\u0648\u0627\u0641\u0642") : wxString("OK"), wxDefaultPosition, wxSize(90, 30), wxBORDER_NONE);
        btnOk->SetBackgroundColour(colBlue);
        btnOk->SetForegroundColour(*wxWHITE);

        auto* btnCancel = new wxButton(this, wxID_CANCEL, arabic ? wxString(L"\u0625\u0644\u063A\u0627\u0621") : wxString("Cancel"), wxDefaultPosition, wxSize(90, 30), wxBORDER_NONE);
        btnCancel->SetBackgroundColour(colBtn);
        btnCancel->SetForegroundColour(pal.textWhite);

        btnRow->Add(btnOk, 0, wxALIGN_CENTER_VERTICAL);
        btnRow->AddSpacer(8);
        btnRow->Add(btnCancel, 0, wxALIGN_CENTER_VERTICAL);
        root->Add(btnRow, 0, wxEXPAND | wxALL, 18);

        btnEye->Bind(wxEVT_BUTTON, [this, inputRow](wxCommandEvent&) {
            m_revealed = !m_revealed;
            if (m_revealed) {
                m_txtVisible->SetValue(m_txtPass->GetValue());
                m_txtPass->Hide();
                m_txtVisible->Show();
                m_txtVisible->SetFocus();
                m_txtVisible->SetInsertionPointEnd();
            }
            else {
                m_txtPass->SetValue(m_txtVisible->GetValue());
                m_txtVisible->Hide();
                m_txtPass->Show();
                m_txtPass->SetFocus();
                m_txtPass->SetInsertionPointEnd();
            }
            inputRow->Layout();
            });

        auto onConfirm = [this]() { EndModal(wxID_OK); };
        m_txtPass->Bind(wxEVT_TEXT_ENTER, [onConfirm](wxCommandEvent&) { onConfirm(); });
        m_txtVisible->Bind(wxEVT_TEXT_ENTER, [onConfirm](wxCommandEvent&) { onConfirm(); });
        btnOk->Bind(wxEVT_BUTTON, [onConfirm](wxCommandEvent&) { onConfirm(); });
        btnCancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EndModal(wxID_CANCEL); });

        Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_ESCAPE) { EndModal(wxID_CANCEL); return; }
            e.Skip();
            });

        SetSizerAndFit(root);
        CentreOnParent();
        m_txtPass->SetFocus();
    }

    wxString GetValue() const {
        return m_revealed ? m_txtVisible->GetValue() : m_txtPass->GetValue();
    }

private:
    wxTextCtrl* m_txtPass = nullptr;
    wxTextCtrl* m_txtVisible = nullptr;
    bool m_revealed = false;
};



class ArkivQuickJobFrame : public wxFrame {
public:
    enum class Kind { ExtractHere, ExtractTo, QuickCompress7z, QuickCompressZip };


    // فحص ما إذا كان الملف جزءاً ثانوياً من أرشيف مقسم والجزء الأول موجود بجانبه
    static bool IsSecondarySplitVolume(const wxString& filePath) {
        wxFileName fn(filePath);
        const wxString dir = fn.GetPathWithSep();
        const wxString fullName = fn.GetFullName();
        const wxString lowerName = fullName.Lower();

        // 1. نمط name.part2.rar / name.part02.rar / name.part002.rar
        wxRegEx rePart(R"(^(.+)\.part([0-9]+)\.(rar|exe)$)", wxRE_ICASE);
        if (rePart.Matches(fullName)) {
            wxString base = rePart.GetMatch(fullName, 1);
            wxString numStr = rePart.GetMatch(fullName, 2);
            wxString ext = rePart.GetMatch(fullName, 3);
            long partNum = 0;
            if (numStr.ToLong(&partNum) && partNum > 1) {
                for (int pad = 1; pad <= 4; ++pad) {
                    wxString cand1 = dir + base + wxString::Format(".part%0*d.", pad, 1) + ext;
                    if (wxFileExists(cand1)) return true;
                }
            }
        }

        // 2. نمط التقسيم الرقمي name.7z.002 / name.zip.002 / name.002
        wxRegEx reNum(R"(^(.+)\.([0-9]{3,4})$)", wxRE_ICASE);
        if (reNum.Matches(fullName)) {
            wxString base = reNum.GetMatch(fullName, 1);
            wxString numStr = reNum.GetMatch(fullName, 2);
            long volNum = 0;
            if (numStr.ToLong(&volNum) && volNum > 1) {
                wxString firstVol = dir + base + wxString::Format(".%0*d", (int)numStr.length(), 1);
                if (wxFileExists(firstVol)) return true;
            }
        }

        // 3. نمط الأجزاء القديمة name.r00 .. name.r99 أو name.z01 .. name.z99
        wxRegEx reOldRar(R"(^(.+)\.r([0-9]{2})$)", wxRE_ICASE);
        if (reOldRar.Matches(fullName)) {
            wxString base = reOldRar.GetMatch(fullName, 1);
            if (wxFileExists(dir + base + ".rar")) return true;
        }
        wxRegEx reOldZip(R"(^(.+)\.z([0-9]{2})$)", wxRE_ICASE);
        if (reOldZip.Matches(fullName)) {
            wxString base = reOldZip.GetMatch(fullName, 1);
            if (wxFileExists(dir + base + ".zip")) return true;
        }

        return false;
    }

    ArkivQuickJobFrame(Kind kind, const wxArrayString& sources)
        : wxFrame(nullptr, wxID_ANY, "Arkiv", wxDefaultPosition, wxSize(440, 150), wxCAPTION | wxSYSTEM_MENU | wxMINIMIZE_BOX | wxCLIP_CHILDREN),
        m_kind(kind), m_sources(sources), m_arabic(IsArabicUi()) {

        // تجاهل فوري وصامت للأجزاء الثانوية عند فك الضغط المتعدد من قائمة ويندوز
        if ((kind == Kind::ExtractHere || kind == Kind::ExtractTo) && !m_sources.IsEmpty()) {
            if (IsSecondarySplitVolume(m_sources.Item(0))) {
                m_ignoredSecondary = true;
                CallAfter([this]() { Close(true); });
                return;
            }
        }

        m_appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        wxIcon appIcon;
        const wxString cands[] = { m_appDir + "\\Assets\\png\\arkiv-256.png", m_appDir + "/../Resources/Assets/png/arkiv-256.png", m_appDir + "/../share/arkiv/Assets/png/arkiv-256.png" };
        for (const auto& p : cands) { if (wxFileExists(p)) { wxImage im(p, wxBITMAP_TYPE_PNG); if (im.IsOk()) { appIcon.CopyFromBitmap(wxBitmap(im)); SetIcon(appIcon); } break; } }
        wxConfig qCfg("Arkiv");
        const bool qDark = qCfg.ReadBool("DarkTheme", true);
        const int langIdx = (int)qCfg.ReadLong("LangIndex", 0);
        const auto pal = arkiv::ThemePalette::Create(qDark);
        arkiv::ApplyWindowTheme(this, pal.bgDark, qDark, appIcon);
        wxPanel* panel = new wxPanel(this); panel->SetBackgroundColour(pal.bgDark);
        wxBoxSizer* box = new wxBoxSizer(wxVERTICAL);
        m_label = new wxStaticText(panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
        m_label->SetForegroundColour(pal.textWhite);
        wxFont qFont = m_label->GetFont(); qFont.SetPointSize(10); qFont.SetWeight(wxFONTWEIGHT_BOLD); m_label->SetFont(qFont);
        m_gauge = new wxGauge(panel, wxID_ANY, 100, wxDefaultPosition, wxSize(-1, 16), wxGA_HORIZONTAL | wxGA_SMOOTH);
        box->AddStretchSpacer(1);
        box->Add(m_label, 0, wxEXPAND | wxLEFT | wxRIGHT, 20);
        box->AddSpacer(10);
        box->Add(m_gauge, 0, wxEXPAND | wxLEFT | wxRIGHT, 20);
        box->AddStretchSpacer(1);
        panel->SetSizer(box);

        if (m_arabic) { SetLayoutDirection(wxLayout_RightToLeft); panel->SetLayoutDirection(wxLayout_RightToLeft); }
        const wxString firstSrc = m_sources.IsEmpty() ? wxString() : m_sources.Item(0);
        wxFileName fn(firstSrc);
        if ((kind == Kind::QuickCompress7z || kind == Kind::QuickCompressZip) && m_sources.GetCount() > 1) {
            const wxString ext = (kind == Kind::QuickCompress7z) ? "7z" : "zip";
            const wxString fnDir = wxFileName(fn.GetPath()).GetFullName();
            const wxString defName = fnDir.IsEmpty() ? wxString("Archive") : fnDir;
            m_customArchiveName = arkiv::PromptMultiArchiveName(this, pal, qDark, langIdx, defName, ext, appIcon);
            if (m_customArchiveName.IsEmpty()) { CallAfter([this]() { Close(true); }); return; }
        }
        const wxString verb = (kind == Kind::QuickCompress7z || kind == Kind::QuickCompressZip) ? (m_arabic ? wxString(L"\u062C\u0627\u0631\u064A \u0627\u0644\u0636\u063A\u0637: ") : wxString("Compressing: ")) : (m_arabic ? wxString(L"\u062C\u0627\u0631\u064A \u0641\u0643 \u0627\u0644\u0636\u063A\u0637: ") : wxString("Extracting: "));

        m_label->SetLabel(verb + (m_customArchiveName.IsEmpty() ? fn.GetFullName() : m_customArchiveName));
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) { if (m_running.load() && e.CanVeto()) { e.Veto(); return; } e.Skip(); });

        CentreOnScreen(); CallAfter([this]() { StartJob(wxString()); });
    }

    bool ShouldSkipShow() const { return m_ignoredSecondary; }

private:
    Kind m_kind; wxArrayString m_sources; wxString m_customArchiveName, m_appDir; bool m_arabic;
    bool m_ignoredSecondary = false;
    int m_attempts = 0; std::atomic_bool m_running{ false }; wxStaticText* m_label = nullptr; wxGauge* m_gauge = nullptr;

    // فحص سريع لمنع تكرار اسم المجلد (Folder/Folder) عند اختيار "فك إلى مجلد"
    bool ArchiveHasSingleMatchingRoot(const wxString& archivePath, const wxString& expectedFolderName, const wxString& password) const {
        wxString listArgs = "l -slt " + QuoteArg(archivePath);
        if (!password.IsEmpty()) listArgs += " " + QuoteArg("-p" + password);
        SevenZipResult lr = RunSevenZipCapture(m_appDir, listArgs, nullptr, 512 * 1024);
        if (lr.launchError != 0 || lr.exitCode != 0) return false;

        wxArrayString lines = wxSplit(Utf8OrRaw(lr.output), '\n', '\0');
        wxString singleRoot;
        bool inEntries = false;
        for (wxString line : lines) {
            line.Trim(true).Trim(false);
            if (line.StartsWith("----------")) { inEntries = true; continue; }
            if (!inEntries || !line.StartsWith("Path = ")) continue;
            wxString p = line.Mid(7);
            p.Replace("\\", "/");
            while (p.StartsWith("/")) p = p.Mid(1);
            while (p.EndsWith("/")) p.RemoveLast();
            if (p.IsEmpty()) continue;

            int slash = p.Find('/');
            wxString root = (slash == wxNOT_FOUND) ? p : p.Left(slash);
            if (singleRoot.IsEmpty()) {
                singleRoot = root;
            }
            else if (singleRoot.CmpNoCase(root) != 0) {
                return false; // يوجد أكثر من عنصر في الجذر
            }
        }
        return !singleRoot.IsEmpty() && singleRoot.CmpNoCase(expectedFolderName) == 0;
    }

    void StartJob(const wxString& password) {
        if (m_ignoredSecondary || m_sources.IsEmpty()) { Close(true); return; }
        const wxString firstSrc = m_sources.Item(0); const wxString dir = wxFileName(firstSrc).GetPath(); wxString args;
        if (m_kind == Kind::QuickCompress7z || m_kind == Kind::QuickCompressZip) {
            wxString srcArgs;
            for (const auto& s : m_sources) { if (!wxFileExists(s) && !wxDirExists(s)) { Fail(m_arabic ? wxString(L"\u0627\u0644\u0645\u0635\u062F\u0631 \u0627\u0644\u0645\u062D\u062F\u062F \u063A\u064A\u0631 \u0645\u0648\u062C\u0648\u062F.") : wxString("The selected item no longer exists.")); return; } srcArgs += " " + QuoteArg(s); }
            const wxString ext = (m_kind == Kind::QuickCompress7z) ? ".7z" : ".zip"; const wxString tFlag = (m_kind == Kind::QuickCompress7z) ? "-t7z" : "-tzip";
            const wxString outArc = m_customArchiveName.IsEmpty() ? (firstSrc + ext) : (TrimTrailingSlash(dir) + wxFILE_SEP_PATH + m_customArchiveName);
            args = "a " + tFlag + " -mx=9 -y -bsp1 " + QuoteArg(outArc) + srcArgs;
        }
        else {
            if (!wxFileExists(firstSrc)) { Fail(m_arabic ? wxString(L"\u0645\u0644\u0641 \u0627\u0644\u0623\u0631\u0634\u064A\u0641 \u063A\u064A\u0631 \u0645\u0648\u062C\u0648\u062F.") : wxString("The archive file no longer exists.")); return; }
            wxString out = TrimTrailingSlash(dir);
            if (m_kind == Kind::ExtractTo) {
                const wxString stem = wxString(arkiv::ArchiveBaseName(firstSrc.ToStdWstring()));
                if (!ArchiveHasSingleMatchingRoot(firstSrc, stem, password)) {
                    wxString baseOut = out + wxFILE_SEP_PATH + stem;
                    out = baseOut;
                    if (wxFileExists(out) && !wxDirExists(out)) {
                        out = baseOut + "_extracted";
                        int suffix = 2;
                        while (wxFileExists(out) && !wxDirExists(out)) out = baseOut + wxString::Format("_extracted_%d", suffix++);
                    }
                    if (!wxDirExists(out)) wxFileName::Mkdir(out, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                }
            }
            out = TrimTrailingSlash(out);
            args = "x " + QuoteArg(firstSrc) + " " + QuoteArg("-o" + out) + " -y -bsp1";
        }
        if (!password.IsEmpty()) args += " " + QuoteArg("-p" + password);
        if (!IsShown()) Show();
        m_gauge->SetValue(0);
        m_running = true;
        const wxString appDir = m_appDir;
        std::thread([this, appDir, args]() {
            SevenZipResult r = RunSevenZipCapture(appDir, args, [this](int pct) {
                CallAfter([this, pct]() { m_gauge->SetValue(pct); });
                });
            CallAfter([this, r]() { OnJobDone(r); });
            }).detach();
    }

    void OnJobDone(const SevenZipResult& r) {
        m_running = false;
        if (r.launchError == 0 && (r.exitCode == 0 || r.output.find("Everything is Ok") != std::string::npos)) { Close(true); return; }
        const wxString txt = Utf8OrRaw(r.output);
        const bool isPwd = (r.launchError == 0) && (m_kind != Kind::QuickCompress7z && m_kind != Kind::QuickCompressZip) && LooksLikePasswordError(txt);
        if (isPwd && m_attempts < 3) {
            ++m_attempts;
            wxString msg = m_arabic ? wxString(L"\u0627\u0644\u0623\u0631\u0634\u064A\u0641 \u0645\u062D\u0645\u064A \u0628\u0643\u0644\u0645\u0629 \u0645\u0631\u0648\u0631:") : wxString("Enter archive password:");
            wxPasswordEntryDialog dlg(this, msg, "Arkiv");
            if (dlg.ShowModal() == wxID_OK) { StartJob(dlg.GetValue()); return; }
            Close(true);
            return;
        }
        wxString err = m_arabic ? wxString(L"\u0641\u0634\u0644\u062A \u0627\u0644\u0639\u0645\u0644\u064A\u0629.") : wxString("Operation failed.");
        if (r.launchError == 2 || r.launchError == 3) err = m_arabic ? wxString(L"\u0645\u062D\u0631\u0643 \u0627\u0644\u0636\u063A\u0637 \u063A\u064A\u0631 \u0645\u0648\u062C\u0648\u062F.") : wxString("7-Zip engine not found.");
        else if (r.launchError != 0) err = wxString::Format("System error: %lu", (unsigned long)r.launchError);
        else err += "\n" + CleanOutputTail(r.output);
        Fail(err);
    }

    void Fail(const wxString& message) {
        wxConfig cfg("Arkiv");
#ifdef _WIN32
        DWORD appsLight = 1, sz = sizeof(appsLight);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz);
        const bool isDark = cfg.ReadBool("DarkTheme", appsLight == 0);
#else
        const bool isDark = cfg.ReadBool("DarkTheme", true);
#endif
        const bool isRtl = (cfg.ReadLong("LangIndex", 0) == 0);
        arkiv::ShowArkivMsgBox(this, arkiv::ThemePalette::Create(isDark), isDark, isRtl, message, "Arkiv", wxOK | wxICON_ERROR);
        Close(true);
    }
};

