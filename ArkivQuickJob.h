#pragma once
#include <wx/wx.h>
#include <wx/gauge.h>
#include <wx/config.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/textdlg.h>
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include "ArkivTheme.h"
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
class ArkivQuickJobFrame : public wxFrame {
public:
    enum class Kind { ExtractHere, ExtractTo, QuickCompress7z, QuickCompressZip };
    ArkivQuickJobFrame(Kind kind, const wxArrayString& sources)
        : wxFrame(nullptr, wxID_ANY, "Arkiv", wxDefaultPosition, wxSize(440, 150), wxCAPTION | wxSYSTEM_MENU | wxMINIMIZE_BOX | wxCLIP_CHILDREN),
        m_kind(kind), m_sources(sources), m_arabic(IsArabicUi()) {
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
private:
    Kind m_kind; wxArrayString m_sources; wxString m_customArchiveName, m_appDir; bool m_arabic; int m_attempts = 0; std::atomic_bool m_running{ false }; wxStaticText* m_label = nullptr; wxGauge* m_gauge = nullptr;
    void StartJob(const wxString& password) {
        if (m_sources.IsEmpty()) { Close(true); return; }
        const wxString firstSrc = m_sources.Item(0); const wxString dir = wxFileName(firstSrc).GetPath(); wxString args;
        if (m_kind == Kind::QuickCompress7z || m_kind == Kind::QuickCompressZip) {
            wxString srcArgs;
            for (const auto& s : m_sources) { if (!wxFileExists(s) && !wxDirExists(s)) { Fail(m_arabic ? wxString(L"\u0627\u0644\u0645\u0635\u062F\u0631 \u0627\u0644\u0645\u062D\u062F\u062F \u063A\u064A\u0631 \u0645\u0648\u062C\u0648\u062F.") : wxString("The selected item no longer exists.")); return; } srcArgs += " " + QuoteArg(s); }
            const wxString ext = (m_kind == Kind::QuickCompress7z) ? ".7z" : ".zip"; const wxString tFlag = (m_kind == Kind::QuickCompress7z) ? "-t7z" : "-tzip";
            const wxString outArc = m_customArchiveName.IsEmpty() ? (firstSrc + ext) : (TrimTrailingSlash(dir) + wxFILE_SEP_PATH + m_customArchiveName);
            args = "a " + tFlag + " -mx=9 -y -bsp1 " + QuoteArg(outArc) + srcArgs;
        } else {
            if (!wxFileExists(firstSrc)) { Fail(m_arabic ? wxString(L"\u0645\u0644\u0641 \u0627\u0644\u0623\u0631\u0634\u064A\u0641 \u063A\u064A\u0631 \u0645\u0648\u062C\u0648\u062F.") : wxString("The archive file no longer exists.")); return; }
            wxString out = dir;
            if (m_kind == Kind::ExtractTo) {
                wxString baseOut = TrimTrailingSlash(dir) + wxFILE_SEP_PATH + wxString(arkiv::ArchiveBaseName(firstSrc.ToStdWstring())); out = baseOut;
                if (wxFileExists(out) && !wxDirExists(out)) { out = baseOut + "_extracted"; int suffix = 2; while (wxFileExists(out) && !wxDirExists(out)) out = baseOut + wxString::Format("_extracted_%d", suffix++); }
                if (!wxDirExists(out)) wxFileName::Mkdir(out, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
            }
            out = TrimTrailingSlash(out); args = "x " + QuoteArg(firstSrc) + " " + QuoteArg("-o" + out) + " -y -bsp1";
        }
        if (!password.IsEmpty()) args += " " + QuoteArg("-p" + password);
        if (!IsShown()) Show(); m_gauge->SetValue(0); m_running = true; const wxString appDir = m_appDir;
        std::thread([this, appDir, args]() { SevenZipResult r = RunSevenZipCapture(appDir, args, [this](int pct) { CallAfter([this, pct]() { m_gauge->SetValue(pct); }); }); CallAfter([this, r]() { OnJobDone(r); }); }).detach();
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
            Close(true); return;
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
        DWORD appsLight = 1, sz = sizeof(appsLight); RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz); const bool isDark = cfg.ReadBool("DarkTheme", appsLight == 0);
#else
        const bool isDark = cfg.ReadBool("DarkTheme", true);
#endif
        const bool isRtl = (cfg.ReadLong("LangIndex", 0) == 0);



        arkiv::ShowArkivMsgBox(this, arkiv::ThemePalette::Create(isDark), isDark, isRtl, message, "Arkiv", wxOK | wxICON_ERROR);
        Close(true);
    }
};
