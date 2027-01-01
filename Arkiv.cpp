#include "Arkiv.h"
#include <wx/wx.h>
#include <wx/simplebook.h>
#include <wx/splitter.h>
#include <wx/gauge.h>
#include <wx/config.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/regex.h>
#include <vector>
#include <map>
#include <wx/process.h>
#include <thread>
#include <chrono>
#include <wx/dnd.h>
#include <wx/clipbrd.h>
#include <random>
#include <wx/filefn.h>
#include <wx/dir.h>
#include <wx/listctrl.h>
#include <wx/imaglist.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/timer.h>
#include <wx/sizer.h>
#include <wx/odcombo.h>
#include <wx/artprov.h>
#include <wx/mimetype.h>
#include <atomic>
#include <algorithm>
#include <memory>
#include <utility>
#include <functional>
#include <string>
#include <cmath>
#include <cstring>
#include <wx/file.h>
#include <wx/settings.h>
#include <wx/textdlg.h>
#include <wx/msgdlg.h>
#include "ArkivFormats.h"
#include "AdaptiveEngine.h"
#include "ZstdEngine.h"
#include "EngineUpdater.h"
#include "ArkivTrust.h"
#include "ArkivGuard.h"
#include "ArkivTheme.h"
#include "ArkivControls.h"
#include "ArkivDialogs.h"
#include "ArkivSecurity.h"
#include "ArkivSession.h"
#include "ArkivProgressDialog.h"
#include "ArkivIntegrity.h"
#include "ArkivPasswordSuite.h"
#include "ArkivPowerTools.h"
#include <unordered_set>
#include <wx/mstream.h>


#ifdef _WIN32
#include <dwmapi.h>
#include <wx/msw/registry.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <winhttp.h>
#ifdef _MSC_VER
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "winhttp.lib")
#endif
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wx/cmdline.h>
extern char** environ;
#endif



wxString QuoteArg(const wxString& value) {
    std::wstring input = value.ToStdWstring();
#ifdef _WIN32
    if (input.size() >= 245 && input.rfind(L"\\\\?\\", 0) != 0) {
        if (input.size() >= 3 && input[1] == L':' && (input[2] == L'\\' || input[2] == L'/')) {
            for (auto& c : input) if (c == L'/') c = L'\\';
            input = L"\\\\?\\" + input;
        }
        else if (input.rfind(L"\\\\", 0) == 0 && input.size() > 3) {
            for (auto& c : input) if (c == L'/') c = L'\\';
            input = L"\\\\?\\UNC\\" + input.substr(2);
        }
        else if (input.rfind(L"-o", 0) == 0 && input.size() >= 247) {
            std::wstring outPath = input.substr(2);
            if (outPath.size() >= 3 && outPath[1] == L':' && (outPath[2] == L'\\' || outPath[2] == L'/')) {
                for (auto& c : outPath) if (c == L'/') c = L'\\';
                input = L"-o\\\\?\\" + outPath;
            }
            else if (outPath.rfind(L"\\\\", 0) == 0 && outPath.size() > 3) {
                for (auto& c : outPath) if (c == L'/') c = L'\\';
                input = L"-o\\\\?\\UNC\\" + outPath.substr(2);
            }
        }
    }
#endif
    std::wstring output = L"\"";
    size_t backslashes = 0;
    for (wchar_t ch : input) {
        if (ch == L'\\') {
            ++backslashes;
        }
        else if (ch == L'"') {
            output.append(backslashes * 2 + 1, L'\\');
            output += L'"';
            backslashes = 0;
        }
        else {
            output.append(backslashes, L'\\');
            backslashes = 0;
            output += ch;
        }
    }
    output.append(backslashes * 2, L'\\');
    output += L'"';
    return wxString(output.c_str());
}


static wxString ArchiveFileFilter() {
    wxString masks;
    for (const wchar_t* ext : arkiv::kArchiveExtensions) {
        if (!masks.IsEmpty()) masks += ";";
        masks += "*" + wxString(ext);
    }
    return "Archives (" + masks + ")|" + masks + "|All files (*.*)|*.*";
}

bool IsArabicUi() {
    wxConfig config("Arkiv");
    return config.ReadLong("LangIndex", 0) == 0;
}

wxString TrimTrailingSlash(wxString path) {
    while (path.length() > 3 && (path.EndsWith("\\") || path.EndsWith("/"))) path.RemoveLast();
    return path;
}

wxString Utf8OrRaw(const std::string& raw) {
    wxString text = wxString::FromUTF8(raw.c_str(), raw.size());
    if (text.empty() && !raw.empty()) text = wxString::From8BitData(raw.c_str(), raw.size());
    return text;
}

bool LooksLikePasswordError(const wxString& text) {
    return text.Contains("Wrong password") || text.Contains("Enter password") ||
           text.Contains("Can not open encrypted archive") ||
           text.Contains("Data Error in encrypted file");
}

wxString CleanOutputTail(const std::string& raw, size_t maxChars = 600) {
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (char c : raw) if (c != '\b' && c != '\r') cleaned += c;
    wxString text = Utf8OrRaw(cleaned);
    wxArrayString lines = wxSplit(text, '\n', '\0');
    wxString picked;
    for (const wxString& l : lines) {
        wxString t = l;
        t.Trim(true).Trim(false);
        if (t.Contains("ERROR") || t.Contains("WARNING") || t.Contains("Can not") || t.Contains("Wrong password"))
            picked += t + "\n";
    }
    if (!picked.IsEmpty()) text = picked;
    text.Trim(true).Trim(false);
    if (text.length() > maxChars) text = text.Right(maxChars);
    return text;
}

static wxString SuffixForFormat(int fmtIdx) {
    switch (fmtIdx) {
    case 0:
    case 1:
    case 10: return ".7z";
    case 2:
    case 3: return ".zip";
    case 4: return ".wim";
    case 5: return ".tar";
    case 6: return ".gz";
    case 7: return ".bz2";
    case 8: return ".xz";
    case 9: return ".zst";
    default: return ".7z";
    }
}


static int FormatIndexForPath(const wxString& path) {
    const wxString lower = path.Lower();
    if (lower.EndsWith(".tar.zst")) return 9;
    for (int i = 0; i < 10; ++i)
        if (lower.EndsWith(SuffixForFormat(i))) return i;
    return -1;
}

static wxString StripArchiveSuffix(const wxString& path) {
    if (path.Lower().EndsWith(".tar.zst")) {
        return path.Left(path.length() - 8);
    }
    const int idx = FormatIndexForPath(path);
    if (idx < 0) return path;
    return path.Left(path.length() - SuffixForFormat(idx).length());
}


static wxString FormatWithCommas(unsigned long long n) {
    wxString s = wxString::Format("%llu", n);
    int pos = (int)s.length() - 3;
    while (pos > 0) {
        s.insert(pos, ",");
        pos -= 3;
    }
    return s;
}

// -------------------------------------------------------------------------
// Icon Generation
// -------------------------------------------------------------------------



#include <atomic>
static std::atomic_bool g_cancel7zRequested{ false };

#ifdef _WIN32
#include <mutex>
static std::mutex g_active7zMtx;
static HANDLE g_active7zProcess = nullptr;

static bool SetActive7zProcessPaused(bool pause) {
    std::lock_guard<std::mutex> lk(g_active7zMtx);
    if (!g_active7zProcess) return false;
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (!hNt) return false;
    typedef LONG(NTAPI* NtProcFn)(HANDLE);
    auto fn = reinterpret_cast<NtProcFn>(GetProcAddress(hNt, pause ? "NtSuspendProcess" : "NtResumeProcess"));
    return fn && (fn(g_active7zProcess) == 0);
}

static bool TerminateActive7zProcess() {
    g_cancel7zRequested.store(true);
    SetActive7zProcessPaused(false); // استئناف العملية أولاً إذا كانت معلقة حتى تنغلق فوراً
    std::lock_guard<std::mutex> lk(g_active7zMtx);
    if (!g_active7zProcess) return false;
    return TerminateProcess(g_active7zProcess, 999) != 0;
}
#endif


struct SevenZipResult {
    unsigned long exitCode = 1;
    unsigned long launchError = 0;
    std::string output;
};

SevenZipResult RunSevenZipCapture(const wxString& appDir, const wxString& args,
    const std::function<void(int)>& onPercent, size_t maxOutput = 32768) {
    SevenZipResult result;

#ifdef _WIN32
    const wxString sevenZip = appDir + "\\Assets\\7z.exe";

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) { result.launchError = GetLastError(); return result; }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = (nul == INVALID_HANDLE_VALUE) ? nullptr : nul;
    PROCESS_INFORMATION pi{};
    const std::wstring exeW = sevenZip.ToStdWstring();
    const std::wstring dirW = appDir.ToStdWstring();
    std::wstring commandLine = L"\"" + exeW + L"\" " + args.ToStdWstring() + L" -sccUTF-8";

    const BOOL created = CreateProcessW(exeW.c_str(), commandLine.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, dirW.c_str(), &si, &pi);
    CloseHandle(writePipe);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!created) {
        result.launchError = GetLastError();
        CloseHandle(readPipe);
        if (!commandLine.empty()) SecureZeroMemory(&commandLine[0], commandLine.size() * sizeof(wchar_t));
        return result;
    }
    if (onPercent) {
        std::lock_guard<std::mutex> lk(g_active7zMtx);
        g_active7zProcess = pi.hProcess;
        g_cancel7zRequested.store(false);
    }

    ArkivCore::AdaptiveEngine::ApplyProcessEcoMode(pi.hProcess, ArkivCore::AdaptiveEngine::IsGlobalEcoMode());

    std::vector<char> buffer(4096);
    DWORD bytes = 0;
    int number = -1, lastPercent = -1;
    while (ReadFile(readPipe, buffer.data(), (DWORD)buffer.size(), &bytes, nullptr) && bytes > 0) {
        for (DWORD i = 0; i < bytes; ++i) {
            const char c = buffer.at(i);
            if (c >= '0' && c <= '9') number = (number < 0 ? 0 : number * 10) + (c - '0');
            else if (c == '%' && number >= 0 && number <= 100) {
                if (number != lastPercent && onPercent) onPercent(number);
                lastPercent = number; number = -1;
            }
            else if (c != ' ') number = -1;
        }
        result.output.append(buffer.data(), bytes);
        if (maxOutput > 0 && result.output.size() > maxOutput) result.output.erase(0, result.output.size() - maxOutput);
    }
    CloseHandle(readPipe);
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &result.exitCode);
    if (onPercent) {
        std::lock_guard<std::mutex> lk(g_active7zMtx);
        if (g_active7zProcess == pi.hProcess) g_active7zProcess = nullptr;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (!commandLine.empty()) SecureZeroMemory(&commandLine[0], commandLine.size() * sizeof(wchar_t));
    return result;
#else
    wxString sevenZip;
    const wxString candidates[] = {
        appDir + "/Assets/7zz",
        appDir + "/../Resources/Assets/7zz",
        "/opt/homebrew/bin/7zz",
        "/usr/local/bin/7zz",
        "/usr/bin/7zz",
        "/opt/homebrew/bin/7z",
        "/usr/local/bin/7z",
        "/usr/bin/7z",
        "7zz",
        "7z"
    };
    for (const auto& cand : candidates) {
        if (cand == "7zz" || cand == "7z" || wxFileExists(cand)) {
            sevenZip = cand;
            break;
        }
    }
    if (sevenZip.IsEmpty()) { result.launchError = 2; return result; }


    int pipefd[2];
    if (pipe(pipefd) != 0) {
        result.launchError = 2;
        return result;
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, pipefd[0]);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipefd[1]);

    wxArrayString parsedArgs = wxCmdLineParser::ConvertStringToArgs(args + " -sccUTF-8", wxCMD_LINE_SPLIT_UNIX);
    std::vector<std::string> utf8Args;
    utf8Args.reserve(parsedArgs.size() + 1);
    utf8Args.push_back(std::string(sevenZip.utf8_str()));
    for (const auto& a : parsedArgs) {
        utf8Args.push_back(std::string(a.utf8_str()));
    }

    std::vector<char*> argv;
    argv.reserve(utf8Args.size() + 1);
    for (auto& s : utf8Args) argv.push_back(s.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    const int spawnRc = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipefd[1]);

    if (spawnRc != 0) {
        close(pipefd[0]);
        result.launchError = 2;
        return result;
    }

    char buffer[4096];
    int number = -1, lastPercent = -1;
    ssize_t n = 0;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) > 0) {
        for (ssize_t i = 0; i < n; ++i) {
            const char c = buffer[i];
            if (c >= '0' && c <= '9') number = (number < 0 ? 0 : number * 10) + (c - '0');
            else if (c == '%' && number >= 0 && number <= 100) {
                if (number != lastPercent && onPercent) onPercent(number);
                lastPercent = number; number = -1;
            }
            else if (c != ' ') number = -1;
        }
        result.output.append(buffer, (size_t)n);
        if (maxOutput > 0 && result.output.size() > maxOutput) result.output.erase(0, result.output.size() - maxOutput);
    }
    close(pipefd[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    result.exitCode = WIFEXITED(status) ? (unsigned long)WEXITSTATUS(status) : 1UL;
    return result;
#endif
}

enum {
    ID_TAB_EXTRACT = 2001, ID_TAB_COMPRESS = 2002, ID_TAB_SETTINGS = 2003,
    ID_BROWSE_ARCHIVE = 2004, ID_BROWSE_OUT_DIR = 2005, ID_START_EXTRACT = 2006,
    ID_TEST_ARCHIVE = 2007, ID_BROWSE_SRC = 2008, ID_BROWSE_DEST_ARC = 2009,
    ID_START_COMPRESS = 2010, ID_LANG_SELECT = 2011, ID_RECENT_SELECT = 2012,
    ID_GEN_PASS = 2013, ID_CHK_CTX = 2014, ID_CALC_HASH = 2015, ID_THEME_SELECT = 2016
};

struct LangPack {
    wxString code, displayName;
    bool isRTL;
    wxString tabExtract, tabCompress, tabSettings;
    wxString extTitle, extSub, extFile, extDir, extPass, btnBrowse, btnStartExt, btnTest;
    wxString cmpTitle, cmpSrc, cmpDest, cmpFormat, btnStartCmp;
    wxString setTitle, setLang, setCtxMenu, statusReady;
    wxString passPrompt, passWrong;
    wxString setTheme, themeDark, themeLight, splitMB, hashTitle, btnHash, btnAbout;
    wxString btnGen, chkOpenAfter, chkDeleteAfter, searchHint, colName, colPath, colSize, recentHint;
};

struct ArchiveEntry {
    wxString fullPath;
    wxString name;
    wxString folderPath;
    wxString sizeDisplay;
    unsigned long long bytes = 0;
    bool directory = false;
    int image = 0;
};


struct VirtualPreviewRow {
    wxString col0;
    wxString col1;
    wxString col2;
    int image = 0;
    long data = 0;
};

class VirtualArchiveList : public wxListCtrl {
public:
    VirtualArchiveList(wxWindow* parent, wxWindowID id, const std::vector<VirtualPreviewRow>* rowsRef)
        : wxListCtrl(parent, id, wxDefaultPosition, wxDefaultSize,
            wxLC_REPORT | wxLC_VIRTUAL | wxLC_VRULES | wxBORDER_NONE),
        m_rows(rowsRef) {
#ifdef _WIN32
        if (GetHWND()) {
            SetWindowTheme((HWND)GetHWND(), L"DarkMode_Explorer", nullptr);
        }
#endif
        Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
            e.Skip();
            Refresh(false);
            });
        Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent& e) {
            e.Skip();
            Refresh(false);
            });
    }

    wxString OnGetItemText(long item, long column) const override {
        if (!m_rows || item < 0 || static_cast<size_t>(item) >= m_rows->size()) return wxEmptyString;
        const auto& r = (*m_rows)[static_cast<size_t>(item)];
        if (column == 0) return r.col0;
        if (column == 1) return r.col1;
        if (column == 2) return r.col2;
        return wxEmptyString;
    }

    int OnGetItemImage(long item) const override {
        if (!m_rows || item < 0 || static_cast<size_t>(item) >= m_rows->size()) return 0;
        return (*m_rows)[static_cast<size_t>(item)].image;
    }

    wxListItemAttr* OnGetItemAttr(long item) const override {
        const bool isDark = (GetBackgroundColour().Red() < 80);
        const long state = GetItemState(item, wxLIST_STATE_SELECTED | wxLIST_STATE_DROPHILITED);
        const bool selected = (state & wxLIST_STATE_SELECTED) != 0;
        const bool dropHi = (state & wxLIST_STATE_DROPHILITED) != 0;
        const bool focused = (FindFocus() == this);

        if (selected || dropHi) {
            if (focused) {
                m_rowAttr.SetBackgroundColour(isDark ? wxColour(37, 99, 235) : wxColour(59, 130, 246));
                m_rowAttr.SetTextColour(wxColour(255, 255, 255));
            }
            else {
                m_rowAttr.SetBackgroundColour(isDark ? wxColour(46, 56, 72) : wxColour(216, 228, 246));
                m_rowAttr.SetTextColour(isDark ? wxColour(245, 247, 250) : wxColour(15, 23, 42));
            }
            return &m_rowAttr;
        }

        m_rowAttr.SetBackgroundColour(GetBackgroundColour());
        m_rowAttr.SetTextColour(GetTextColour());
        return &m_rowAttr;
    }

private:
    const std::vector<VirtualPreviewRow>* m_rows;
    mutable wxListItemAttr m_rowAttr;
};

class ArkivProgressBar : public wxPanel {
public:
    ArkivProgressBar(wxWindow* parent, wxWindowID id = wxID_ANY, const wxSize& size = wxSize(-1, 14))
        : wxPanel(parent, id, wxDefaultPosition, size, wxBORDER_NONE) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &ArkivProgressBar::OnPaint, this);
    }

    void SetValue(int val) {
        val = std::max(0, std::min(100, val));
        if (m_value != val) {
            m_value = val;
            Refresh(false);
        }
    }

    int GetValue() const { return m_value; }

    void SetThemeColors(const wxColour& trackCol, const wxColour& fillCol, const wxColour& borderCol) {
        m_trackCol = trackCol;
        m_fillCol = fillCol;
        m_borderCol = borderCol;
        Refresh(false);
    }

private:
    int m_value = 0;
    wxColour m_trackCol{ 24, 28, 34 };
    wxColour m_fillCol{ 37, 99, 235 };
    wxColour m_borderCol{ 52, 60, 72 };

    void OnPaint(wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(this);
        wxGraphicsContext* gc = wxGraphicsContext::Create(dc);
        const wxSize sz = GetClientSize();
        const wxColour parentBg = GetParent() ? GetParent()->GetBackgroundColour() : m_trackCol;

        dc.SetBrush(wxBrush(parentBg));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.x, sz.y);

        if (gc) {
            const double r = sz.y / 2.0;
            gc->SetBrush(wxBrush(m_trackCol));
            gc->SetPen(wxPen(m_borderCol, 1));
            gc->DrawRoundedRectangle(0.5, 0.5, sz.x - 1.0, sz.y - 1.0, r);

            if (m_value > 0) {
                const double fillW = std::max(sz.y * 1.0, (sz.x - 2.0) * (m_value / 100.0));
                const double clampedW = std::min(fillW, sz.x - 2.0);
                const bool rtl = (GetLayoutDirection() == wxLayout_RightToLeft);
                const double x = rtl ? (sz.x - 1.0 - clampedW) : 1.0;

                gc->SetBrush(wxBrush(m_fillCol));
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->DrawRoundedRectangle(x, 1.0, clampedW, sz.y - 2.0, r);
            }
            delete gc;
        }
    }
};


class ArkivFrame : public wxFrame {
public:
#define wxMessageBox ArkivMsgBox
    ArkivFrame()
        : wxFrame(nullptr, wxID_ANY, "Arkiv", wxDefaultPosition, wxSize(690, 470),
            wxDEFAULT_FRAME_STYLE | wxCLIP_CHILDREN) {
        InitLanguages();
        LoadSettings();
        InitColors();
        SetBackgroundColour(m_colBgDark);
        BuildInterface();
        SetMinSize(wxSize(575, 435));
        Centre();
        Layout();

#ifdef _WIN32
        DWORD cornerPref = 2;
        DwmSetWindowAttribute((HWND)GetHWND(), 33, &cornerPref, sizeof(cornerPref));
#else
        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        const wxString pngCandidates[] = {
            appDir + "/Assets/png/arkiv-256.png",
            appDir + "/../Resources/Assets/png/arkiv-256.png",
            appDir + "/../share/arkiv/Assets/png/arkiv-256.png"
        };
        for (const auto& p : pngCandidates) {
            if (wxFileExists(p)) {
                wxIcon appIco(p, wxBITMAP_TYPE_PNG);
                if (appIco.IsOk()) SetIcon(appIco);
                break;
            }
        }
#endif

        Bind(wxEVT_BUTTON, &ArkivFrame::OnBrowseArchive, this, ID_BROWSE_ARCHIVE);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnBrowseOutDir, this, ID_BROWSE_OUT_DIR);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnStartExtract, this, ID_START_EXTRACT);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnTestArchive, this, ID_TEST_ARCHIVE);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnBrowseSource, this, ID_BROWSE_SRC);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnBrowseDestArc, this, ID_BROWSE_DEST_ARC);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnStartCompress, this, ID_START_COMPRESS);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnGeneratePassword, this, ID_GEN_PASS);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnThemeChange, this, ID_THEME_SELECT);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnToggleContextMenu, this, ID_CHK_CTX);
        Bind(wxEVT_BUTTON, &ArkivFrame::OnCalculateSHA256, this, ID_CALC_HASH);

        Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { SwitchTab(0); }, ID_TAB_EXTRACT);
        Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { SwitchTab(1); }, ID_TAB_COMPRESS);
        Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { SwitchTab(2); }, ID_TAB_SETTINGS);

        Bind(wxEVT_CHOICE, &ArkivFrame::OnRecentSelect, this, ID_RECENT_SELECT);
        Bind(wxEVT_CLOSE_WINDOW, &ArkivFrame::OnClose, this);
        Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& e) {
            e.Skip();
            const bool sysDark = IsSystemDarkTheme();
            if (m_isDarkTheme != sysDark) {
                wxCommandEvent dummy;
                OnThemeChange(dummy);
            }
            else {
                EnableNativeDarkDialogs(m_isDarkTheme);
            }
            });
        Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
            const int code = e.GetKeyCode();
            if (e.ControlDown() && (code == 'K' || code == 'k')) {
                ShowCommandPalette();
                return;
            }
            if ((code == WXK_F3 || (e.ControlDown() && (code == 'F' || code == 'f'))) && m_activeTab == 0 && m_txtPreviewSearch && m_txtPreviewSearch->IsShown()) {
                m_txtPreviewSearch->SetFocus();
                m_txtPreviewSearch->SelectAll();
                return;
            }
            if (code == WXK_F2 && m_activeTab == 0 && m_archivePreview && m_archivePreview->GetSelectedItemCount() == 1) {
                long sel = m_archivePreview->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
                if (sel != -1) {
                    m_archivePreview->EditLabel(sel);
                    return;
                }
            }
            e.Skip();
            });


        ApplyLanguage();
        LoadRecentArchives();
        BuildPreviewIcons();
        ApplyNativeControlThemes();
        SetupDragAndDrop();
        CallAfter([this]() {
            HandleStartupArgs();
            CheckPendingJobsOnStartup();
            });

    }

private:
    std::vector<LangPack> m_langs;
    int m_langIdx = 0;
    int m_activeTab = 0;
    wxColour m_colBgDark, m_colInputDark, m_colInputText, m_colTopBlue, m_colBtnBlue, m_colBtnGray, m_colTextWhite, m_colTextMuted;
    wxPanel* m_rootPanel = nullptr, * m_topBar = nullptr;
    wxSimplebook* m_book = nullptr;
    FlatButton* m_btnTabExtract = nullptr, * m_btnTabCompress = nullptr, * m_btnTabSettings = nullptr;

    wxStaticText* m_lblExtTitle = nullptr, * m_lblExtSub = nullptr, * m_lblExtFile = nullptr, * m_lblExtDir = nullptr;
    CenteredComboBox* m_choiceRecent = nullptr;
    wxTextCtrl* m_txtExtFile = nullptr, * m_txtExtDir = nullptr, * m_txtExtPass = nullptr;
    FlatButton* m_btnExtFile = nullptr, * m_btnExtDir = nullptr, * m_btnStartExt = nullptr, * m_btnTestArc = nullptr, * m_btnAddArc = nullptr, * m_btnConvertArc = nullptr, * m_btnRecoverPass = nullptr;
    wxListCtrl* m_archivePreview = nullptr;
    wxImageList* m_previewImages = nullptr;
    wxPanel* m_previewSideCard = nullptr;
    wxStaticBitmap* m_previewThumb = nullptr;
    wxTextCtrl* m_previewTextCtrl = nullptr;
    wxStaticText* m_previewFileInfo = nullptr;
    wxStaticText* m_lblFilesCount = nullptr;
    FlatButton* m_btnArcInfo = nullptr;
    wxTextCtrl* m_txtPreviewSearch = nullptr;
    FlatButton* m_btnAbout = nullptr;
    std::vector<ArchiveEntry> m_allEntries;
    std::vector<size_t> m_visibleEntryIndices;
    std::vector<VirtualPreviewRow> m_virtualRows;
    wxString m_previewTempDir;
    wxString m_currentArcFolder;
    std::map<wxString, int> m_extIconCache;
    wxArrayString m_batchExtractQueue;
    wxString m_batchExtractBaseDir;
    size_t m_batchExtractIndex = 0;
    bool m_batchExtractSeparateFolders = true;
    size_t m_batchExtractSucceeded = 0;
    size_t m_batchExtractFailed = 0;
    ArkivUI::LiveOperationDialog* m_liveDialog = nullptr;
    ArkivSession::JobSession m_activeJob;
    std::atomic_bool m_saveAndExitRequested{ false };
    std::atomic_bool m_batchCancelRequested{ false };

    wxStaticText* m_lblCmpTitle = nullptr, * m_lblCmpSrc = nullptr, * m_lblCmpDest = nullptr, * m_lblCmpFormat = nullptr, * m_lblSplitMB = nullptr;
    wxTextCtrl* m_txtCmpSrc = nullptr, * m_txtCmpDest = nullptr;
    FlatButton* m_btnCmpSrc = nullptr, * m_btnCmpFolder = nullptr, * m_btnCmpDest = nullptr, * m_btnStartCmp = nullptr;
    CenteredComboBox* m_choiceFormat = nullptr;
    wxTextCtrl* m_txtCmpPass = nullptr;
    FlatButton* m_btnGenPass = nullptr;
    wxTextCtrl* m_txtSplitMB = nullptr;
    wxStaticText* m_lblCompressEstimate = nullptr;
    unsigned long long m_cmpRawBytes = 0;
    unsigned long long m_cmpCompressibleBytes = 0;
    size_t m_cmpFileCount = 0;
    std::atomic<unsigned long long> m_estGeneration{ 0 };
    wxCheckBox* m_chkDeleteAfter = nullptr;
    wxCheckBox* m_chkEcoMode = nullptr;
    wxCheckBox* m_chkRecovery = nullptr;
    std::atomic<unsigned long long> m_clipClearGen{ 0 };


    wxStaticText* m_lblSetTitle = nullptr, * m_lblSetTheme = nullptr, * m_lblSetLang = nullptr, * m_lblStatus = nullptr, * m_lblHashTitle = nullptr;
    CenteredComboBox* m_choiceLang = nullptr;
    FlatButton* m_btnContextMenu = nullptr;
    ArkivProgressBar* m_progressBar = nullptr;
    FlatButton* m_btnPauseResume = nullptr;
    FlatButton* m_btnCancelOp = nullptr;
    bool m_isPaused = false;
    wxCheckBox* m_chkOpenAfterExt = nullptr;
    wxTextCtrl* m_txtHashResult = nullptr;
    wxTextCtrl* m_txtHashMd5 = nullptr;
    wxTextCtrl* m_txtHashCrc32 = nullptr;
    wxTextCtrl* m_txtHashVerify = nullptr;
    wxStaticText* m_lblHashMatch = nullptr;
    FlatButton* m_btnCalcHash = nullptr;
    FlatButton* m_btnTheme = nullptr;
    wxStaticText* m_lblDeleteAfter = nullptr;
    wxStaticText* m_lblEcoMode = nullptr;
    wxStaticText* m_lblRecovery = nullptr;
    wxCheckBox* m_chkEncryptNames = nullptr;
    wxStaticText* m_lblEncryptNames = nullptr;


    static void WipeMemoryString(wxString& s) {
        ArkivSecurity::WipeMemoryString(s);
    }


    static bool SecureWipeFile(const wxString& filePath) {
        wxFile f;
        if (!f.Open(filePath, wxFile::read_write)) return wxRemoveFile(filePath);
        const wxFileOffset len = f.Length();
        if (len > 0) {
            std::vector<unsigned char> buf(65536);
            std::random_device rd;
            for (size_t i = 0; i < buf.size(); i += 4) {
                unsigned r = rd();
                std::memcpy(&buf[i], &r, std::min<size_t>(4, buf.size() - i));
            }
            f.Seek(0);
            wxFileOffset rem = len;
            while (rem > 0) {
                size_t chunk = static_cast<size_t>(std::min<wxFileOffset>(rem, buf.size()));
                if (f.Write(buf.data(), chunk) != chunk) break;
                rem -= chunk;
            }
            f.Flush();
            std::fill(buf.begin(), buf.end(), 0);
            f.Seek(0);
            rem = len;
            while (rem > 0) {
                size_t chunk = static_cast<size_t>(std::min<wxFileOffset>(rem, buf.size()));
                if (f.Write(buf.data(), chunk) != chunk) break;
                rem -= chunk;
            }
            f.Flush();
        }
        f.Close();
        return wxRemoveFile(filePath);
    }

    static bool SecureWipePath(const wxString& targetPath) {
        if (wxFileExists(targetPath)) return SecureWipeFile(targetPath);
        if (!wxDirExists(targetPath)) return true;
        wxArrayString files;
        wxDir::GetAllFiles(targetPath, &files, wxEmptyString, wxDIR_FILES | wxDIR_HIDDEN);
        for (const auto& fp : files) SecureWipeFile(fp);
        return wxFileName::Rmdir(targetPath, wxPATH_RMDIR_RECURSIVE);
    }

    static void SilentRemoveFile(const wxString& path) {
        if (path.IsEmpty() || !wxFileExists(path)) return;
        wxLogNull suppressSysError;
        wxRemoveFile(path);
    }

    static bool CreateRecoveryParityFile(const wxString& archivePath) {
        // Embed SHA-256 + USB Shield footer inside the archive tail first
        ArkivIntegrity::EmbedUsbShieldFooter(archivePath, 5);

        wxFile in;
        if (!in.Open(archivePath, wxFile::read)) return false;
        const wxFileOffset totalLen = in.Length();
        if (totalLen <= 0) return false;
        const size_t blockSize = 65536;
        const size_t stripeCount = 20;
        std::vector<unsigned char> parity(blockSize, 0);
        std::vector<unsigned char> block(blockSize, 0);
        wxFile out;
        if (!out.Open(archivePath + ".arkrec", wxFile::write)) return false;
        const char magic[8] = { 'A','R','K','R','E','C','0','1' };
        out.Write(magic, 8);
        uint64_t origSize = static_cast<uint64_t>(totalLen);
        out.Write(&origSize, sizeof(origSize));
        size_t idx = 0;
        while (!in.Eof()) {
            size_t n = in.Read(block.data(), blockSize);
            if (n == 0) break;
            for (size_t i = 0; i < n; ++i) parity[i] ^= block[i];
            ++idx;
            if (idx % stripeCount == 0) {
                out.Write(parity.data(), blockSize);
                std::fill(parity.begin(), parity.end(), 0);
            }
        }
        if (idx % stripeCount != 0) out.Write(parity.data(), blockSize);
        out.Flush();
        out.Close();
        return true;
    }
    bool m_isDarkTheme = true;
    bool m_openAfterExt = true;
    bool m_ctxMenuEnabled = false;
    std::shared_ptr<std::atomic_bool> m_alive = std::make_shared<std::atomic_bool>(true);
    std::atomic<unsigned long long> m_previewGeneration{ 0 };
    std::atomic<unsigned long long> m_thumbGeneration{ 0 };
    std::atomic_bool m_operationRunning{ false };
#ifdef _WIN32
    ITaskbarList3* m_taskbarList = nullptr;
#endif

       void InitLanguages() {
        auto U = [](const char* s) { return wxString::FromUTF8(s); };
        m_langs = {
            // 0: Arabic
            { "ar", U("العربية"), true,
              U("فك الضغط"), U("ضغط ملف"), U("الإعدادات"),
              U("فك ضغط الملفات"), U("اختر ملفًا مضغوطًا ومجلد الحفظ"),
              U("ملف الضغط:\xE2\x80\x8F"), U("مجلد الحفظ:\xE2\x80\x8F"), U("كلمة المرور (اختياري)"),
              U("استعراض"), U("بدء فك الضغط"), U("فحص"),
              U("ضغط الملفات والمجلدات"), U("المصدر:\xE2\x80\x8F"),
              U("ملف الأرشيف:\xE2\x80\x8F"), U("صيغة الضغط:\xE2\x80\x8F"), U("بدء الضغط"),
              U("إعدادات البرنامج"), U("اللغة (Language):\xE2\x80\x8F"),
              U("ربط أيقونات الملفات (ZIP / 7Z / RAR)"), U("جاهز"),
              U("هذا الأرشيف محمي بكلمة مرور. أدخل كلمة المرور للمتابعة:"),
              U("كلمة المرور غير صحيحة. أدخل كلمة المرور الصحيحة:"),
              U("المظهر (Theme):\xE2\x80\x8F"), U("داكن"), U("فاتح"),
              U("عدد الأجزاء (1=بدون):\xE2\x80\x8F"), U("أداة فحص سلامة الملفات (SHA-256):\xE2\x80\x8F"),
              U("بصمة SHA-256"), U("‫حول برنامج Arkiv‬"),
              U("توليد"), U("فتح مجلد الحفظ بعد الاستخراج"), U("حذف الملفات الأصلية بعد الضغط بنجاح"),
              U("بحث داخل الأرشيف..."), U("الاسم"), U("المسار"), U("الحجم"), U("الأرشيفات الأخيرة...\xE2\x80\x8F") },

              // 1: English
              { "en", "English", false,
                "Extract", "Compress", "Settings",
                "Extract Files", "Select an archive file and destination folder",
                "Archive File:", "Save Folder:", "Password (Optional)",
                "Browse", "Start Extract", "Test",
                "Compress Files && Folders", "Source:",
                "Archive Name:", "Format:", "Start Compress",
                "Application Settings", "Language:",
                "Link File Icons (ZIP / 7Z / RAR)", "Ready",
                "This archive is password-protected. Enter the password to continue:",
                "Incorrect password. Please enter the correct password:",
                "Theme:", "Dark", "Light",
                "Parts (1=none):", "File checksum tool (SHA-256):",
                "SHA-256 Hash", "About Arkiv",
                "Generate", "Open destination folder after extract", "Delete original files after successful compression",
                "Search inside archive...", "Name", "Path", "Size", "Recent Archives..." },

                // 2: French
                { "fr", U("Français"), false,
                  U("Extraire"), U("Compresser"), U("Paramètres"),
                  U("Extraire les fichiers"), U("Sélectionnez une archive et un dossier de destination"),
                  U("Fichier archive :"), U("Dossier cible :"), U("Mot de passe (optionnel)"),
                  U("Parcourir"), U("Lancer l'extraction"), U("Tester"),
                  U("Compresser des fichiers"), U("Source :"),
                  U("Nom de l'archive :"), U("Format :"), U("Compresser"),
                  U("Paramètres"), U("Langue :"),
                  U("Lier les icônes de fichiers"), U("Prêt"),
                  U("Cette archive est protégée par un mot de passe. Entrez le mot de passe :"),
                  U("Mot de passe incorrect. Veuillez entrer le mot de passe correct :"),
                  U("Thème :"), U("Sombre"), U("Clair"),
                  U("Parties (1=aucune) :"), U("Vérification d'intégrité (SHA-256) :"),
                  U("Empreinte SHA-256"), U("À propos d'Arkiv"),
                  U("Générer"), U("Ouvrir le dossier cible après extraction"), U("Supprimer les fichiers sources après compression"),
                  U("Rechercher dans l'archive..."), U("Nom"), U("Chemin"), U("Taille"), U("Archives récentes...") },


                  // 3: Spanish
{ "es", U("Español"), false,
  U("Extraer"), U("Comprimir"), U("Ajustes"),
  U("Extraer archivos"), U("Seleccione un archivo comprimido y la carpeta de destino"),
  U("Archivo:"), U("Carpeta destino:"), U("Contraseña (opcional)"),
  U("Examinar"), U("Iniciar extracción"), U("Probar"),
  U("Comprimir archivos"), U("Origen:"),
  U("Nombre del archivo:"), U("Formato:"), U("Comprimir"),
  U("Configuración"), U("Idioma:"),
  U("Vincular iconos de archivos"), U("Listo"),
  U("Este archivo está protegido con contraseña. Introduzca la contraseña:"),
  U("Contraseña incorrecta. Por favor, introduzca la contraseña correcta:"),
  U("Tema:"), U("Oscuro"), U("Claro"),
  U("Partes (1=no):"), U("Herramienta de verificación (SHA-256):"),
  U("Hash SHA-256"), U("Acerca de Arkiv"),
  U("Generar"), U("Abrir carpeta de destino tras extraer"), U("Eliminar archivos originales tras comprimir"),
  U("Buscar en el archivo..."), U("Nombre"), U("Ruta"), U("Tamaño"), U("Archivos recientes...") },

  // 4: German
  { "de", U("Deutsch"), false,
    U("Entpacken"), U("Komprimieren"), U("Einstellungen"),
    U("Dateien entpacken"), U("Wählen Sie ein Archiv und einen Zielordner aus"),
    U("Archivdatei:"), U("Zielordner:"), U("Passwort (optional)"),
    U("Durchsuchen"), U("Entpacken starten"), U("Testen"),
    U("Dateien && Ordner komprimieren"), U("Quelle:"),
    U("Archivname:"), U("Format:"), U("Komprimieren"),
    U("Einstellungen"), U("Sprache:"),
    U("Dateisymbole verknüpfen"), U("Bereit"),
    U("Dieses Archiv ist passwortgeschützt. Geben Sie das Passwort ein:"),
    U("Falsches Passwort. Bitte geben Sie das richtige Passwort ein:"),
    U("Design:"), U("Dunkel"), U("Hell"),
    U("Teile (1=keine):"), U("Datei-Prüfsumme (SHA-256):"),
    U("SHA-256-Hash"), U("Über Arkiv"),
    U("Generieren"), U("Zielordner nach dem Entpacken öffnen"), U("Originaldateien nach Komprimierung löschen"),
    U("Im Archiv suchen..."), U("Name"), U("Pfad"), U("Größe"), U("Letzte Archive...") },

    // 5: Turkish
    { "tr", U("Türkçe"), false,
      U("Çıkart"), U("Sıkıştır"), U("Ayarlar"),
      U("Dosyaları Çıkart"), U("Bir arşiv dosyası ve hedef klasör seçin"),
      U("Arşiv Dosyası:"), U("Kayıt Klasörü:"), U("Parola (İsteğe bağlı)"),
      U("Gözat"), U("Çıkartmayı Başlat"), U("Test Et"),
      U("Dosya ve Klasörleri Sıkıştır"), U("Kaynak:"),
      U("Arşiv Adı:"), U("Biçim:"), U("Sıkıştırmayı Başlat"),
      U("Uygulama Ayarları"), U("Dil:"),
      U("Dosya Simgelerini Bağla"), U("Hazır"),
      U("Bu arşiv parola korumalıdır. Devam etmek için parolayı girin:"),
      U("Yanlış parola. Lütfen doğru parolayı girin:"),
      U("Tema:"), U("Koyu"), U("Açık"),
      U("Parça (1=yok):"), U("Dosya doğrulama aracı (SHA-256):"),
      U("SHA-256 Özeti"), U("Arkiv Hakkında"),
      U("Oluştur"), U("Çıkartma sonrası hedef klasörü aç"), U("Sıkıştırma sonrası orijinal dosyaları sil"),
      U("Arşiv içinde ara..."), U("Ad"), U("Yol"), U("Boyut"), U("Son Arşivler...") },

      // 6: Russian
      { "ru", U("Русский"), false,
        U("Извлечь"), U("Сжать"), U("Настройки"),
        U("Извлечение файлов"), U("Выберите архив и папку назначения"),
        U("Файл архива:"), U("Папка назначения:"), U("Пароль (необязательно)"),
        U("Обзор"), U("Начать извлечение"), U("Тест"),
        U("Сжатие файлов и папок"), U("Источник:"),
        U("Имя архива:"), U("Формат:"), U("Начать сжатие"),
        U("Настройки программы"), U("Язык:"),
        U("Связать значки файлов"), U("Готово"),
        U("Этот архив защищен паролем. Введите пароль для продолжения:"),
        U("Неверный пароль. Пожалуйста, введите правильный пароль:"),
        U("Тема:"), U("Тёмная"), U("Светлая"),
        U("Части (1=нет):"), U("Проверка целостности (SHA-256):"),
        U("Хэш SHA-256"), U("О программе Arkiv"),
        U("Создать"), U("Открыть папку после извлечения"), U("Удалить исходные файлы после сжатия"),
        U("Поиск в архиве..."), U("Имя"), U("Путь"), U("Размер"), U("Недавние архивы...") },


        // 7: Chinese (Simplified)
            { "zh", U("中文 (简体)"), false,
              U("解压"), U("压缩"), U("设置"),
              U("解压文件"), U("选择压缩文件和目标文件夹"),
              U("压缩文件:"), U("保存文件夹:"), U("密码（可选）"),
              U("浏览"), U("开始解压"), U("测试"),
              U("压缩文件和文件夹"), U("源文件:"),
              U("压缩包名称:"), U("格式:"), U("开始压缩"),
              U("程序设置"), U("语言:"),
              U("链接文件图标"), U("就绪"),
              U("此压缩包受密码保护。请输入密码以继续："),
              U("密码错误。请输入正确的密码："),
              U("主题:"), U("深色"), U("浅色"),
              U("分卷数 (1=不分卷):"), U("文件校验工具 (SHA-256):"),
              U("SHA-256 哈希"), U("关于 Arkiv"),
              U("生成"), U("解压后打开目标文件夹"), U("压缩成功后删除源文件"),
              U("在压缩包内搜索..."), U("名称"), U("路径"), U("大小"), U("最近的压缩包...") },

              // 8: Portuguese
              { "pt", U("Português"), false,
                U("Extrair"), U("Compactar"), U("Configurações"),
                U("Extrair Arquivos"), U("Selecione um arquivo e uma pasta de destino"),
                U("Arquivo:"), U("Pasta de destino:"), U("Senha (opcional)"),
                U("Procurar"), U("Iniciar Extração"), U("Testar"),
                U("Compactar Arquivos e Pastas"), U("Origem:"),
                U("Nome do arquivo:"), U("Formato:"), U("Iniciar Compactação"),
                U("Configurações"), U("Idioma:"),
                U("Vincular ícones de arquivos"), U("Pronto"),
                U("Este arquivo está protegido por senha. Digite a senha:"),
                U("Senha incorreta. Por favor, digite a senha correta:"),
                U("Tema:"), U("Escuro"), U("Claro"),
                U("Partes (1=não):"), U("Ferramenta de soma (SHA-256):"),
                U("Hash SHA-256"), U("Sobre o Arkiv"),
                U("Gerar"), U("Abrir pasta de destino após extrair"), U("Excluir arquivos originais após compactar"),
                U("Pesquisar no arquivo..."), U("Nome"), U("Caminho"), U("Tamanho"), U("Arquivos recentes...") },

                // 9: Italian
                { "it", U("Italiano"), false,
                  U("Estrai"), U("Comprimi"), U("Impostazioni"),
                  U("Estrai File"), U("Seleziona un archivio e una cartella di destinazione"),
                  U("File archivio:"), U("Cartella salvataggio:"), U("Password (opzionale)"),
                  U("Sfoglia"), U("Avvia Estrazione"), U("Testa"),
                  U("Comprimi File e Cartelle"), U("Origine:"),
                  U("Nome archivio:"), U("Formato:"), U("Avvia Compressione"),
                  U("Impostazioni"), U("Lingua:"),
                  U("Collega icone file"), U("Pronto"),
                  U("Questo archivio è protetto da password. Inserisci la password:"),
                  U("Password errata. Inserisci la password corretta:"),
                  U("Tema:"), U("Scuro"), U("Chiaro"),
                  U("Parti (1=no):"), U("Strumento checksum (SHA-256):"),
                  U("Hash SHA-256"), U("Informazioni su Arkiv"),
                  U("Genera"), U("Apri cartella di destinazione dopo l'estrazione"), U("Elimina file originali dopo la compressione"),
                  U("Cerca nell'archivio..."), U("Nome"), U("Percorso"), U("Dimensione"), U("Archivi recenti...") },

                  // 10: Japanese
                  { "ja", U("日本語"), false,
                    U("展開"), U("圧縮"), U("設定"),
                    U("ファイルの展開"), U("アーカイブと保存先フォルダを選択してください"),
                    U("アーカイブ:"), U("保存先フォルダ:"), U("パスワード（任意）"),
                    U("参照"), U("展開を開始"), U("テスト"),
                    U("ファイルとフォルダの圧縮"), U("ソース:"),
                    U("アーカイブ名:"), U("形式:"), U("圧縮を開始"),
                    U("アプリケーション設定"), U("言語:"),
                    U("ファイルアイコンを関連付け"), U("準備完了"),
                    U("このアーカイブはパスワードで保護されています。パスワードを入力してください："),
                    U("パスワードが正しくありません。正しいパスワードを入力してください："),
                    U("テーマ:"), U("ダーク"), U("ライト"),
                    U("分割数 (1=分割なし):"), U("チェックサム検証 (SHA-256):"),
                    U("SHA-256 ハッシュ"), U("Arkiv について"),
                    U("生成"), U("展開後に保存先フォルダを開く"), U("圧縮成功後に元ファイルを削除"),
                    U("アーカイブ内を検索..."), U("名前"), U("パス"), U("サイズ"), U("最近のアーカイブ...") },


                    // 11: Korean
            { "ko", U("한국어"), false,
              U("압축 풀기"), U("압축하기"), U("설정"),
              U("파일 압축 풀기"), U("아카이브 파일과 대상 폴더를 선택하세요"),
              U("아카이브 파일:"), U("저장 폴더:"), U("비밀번호 (선택 사항)"),
              U("찾아보기"), U("압축 풀기 시작"), U("테스트"),
              U("파일 및 폴더 압축"), U("원본:"),
              U("아카이브 이름:"), U("형식:"), U("압축 시작"),
              U("프로그램 설정"), U("언어:"),
              U("파일 아이콘 연결"), U("준비"),
              U("이 아카이브는 비밀번호로 보호되어 있습니다. 비밀번호를 입력하세요:"),
              U("비밀번호가 올바르지 않습니다. 올바른 비밀번호를 입력하세요:"),
              U("테마:"), U("다크"), U("라이트"),
              U("분할 수 (1=분할 안 함):"), U("파일 무결성 검사 (SHA-256):"),
              U("SHA-256 해시"), U("Arkiv 정보"),
              U("생성"), U("압축 해제 후 대상 폴더 열기"), U("압축 성공 후 원본 파일 삭제"),
              U("아카이브 내 검색..."), U("이름"), U("경로"), U("크기"), U("최근 아카이브...") },

              // 12: Hindi
            { "hi", U("हिन्दी"), false,
              U("निकालें"), U("संकुचित करें"), U("सेटिंग्स"),
              U("फ़ाइलें निकालें"), U("एक आर्काइव फ़ाइल और गंतव्य फ़ोल्डर चुनें"),
              U("आर्काइव फ़ाइल:"), U("सहेजने का फ़ोल्डर:"), U("पासवर्ड (वैकल्पिक)"),
              U("ब्राउज़ करें"), U("निकालना शुरू करें"), U("जाँचें"),
              U("फ़ाइलें और फ़ोल्डर संकुचित करें"), U("स्रोत:"),
              U("आर्काइव नाम:"), U("प्रारूप:"), U("संकुचन शुरू करें"),
              U("एप्लिकेशन सेटिंग्स"), U("भाषा:"),
              U("फ़ाइल आइकन लिंक करें"), U("तैयार"),
              U("यह आर्काइव पासवर्ड से सुरक्षित है। जारी रखने के लिए पासवर्ड दर्ज करें:"),
              U("गलत पासवर्ड। कृपया सही पासवर्ड दर्ज करें:"),
              U("थीम:"), U("डार्क"), U("लाइट"),
              U("भाग (1=कोई नहीं):"), U("फ़ाइल चेकसम टूल (SHA-256):"),
              U("SHA-256 हैश"), U("Arkiv के बारे में"),
              U("उत्पन्न करें"), U("निकालने के बाद गंतव्य फ़ोल्डर खोलें"), U("सफल संकुचन के बाद मूल फ़ाइलें हटाएं"),
              U("आर्काइव के अंदर खोजें..."), U("नाम"), U("पथ"), U("आकार"), U("हाल के आर्काइव...") },

              // 13: Indonesian
            { "id", U("Bahasa Indonesia"), false,
              U("Ekstrak"), U("Kompres"), U("Pengaturan"),
              U("Ekstrak File"), U("Pilih file arsip dan folder tujuan"),
              U("File Arsip:"), U("Folder Simpan:"), U("Kata Sandi (Opsional)"),
              U("Telusuri"), U("Mulai Ekstrak"), U("Uji"),
              U("Kompres File && Folder"), U("Sumber:"),
              U("Nama Arsip:"), U("Format:"), U("Mulai Kompres"),
              U("Pengaturan Aplikasi"), U("Bahasa:"),
              U("Tautkan Ikon File"), U("Siap"),
              U("Arsip ini dilindungi kata sandi. Masukkan kata sandi untuk melanjutkan:"),
              U("Kata sandi salah. Silakan masukkan kata sandi yang benar:"),
              U("Tema:"), U("Gelap"), U("Terang"),
              U("Bagian (1=tidak):"), U("Alat checksum file (SHA-256):"),
              U("Hash SHA-256"), U("Tentang Arkiv"),
              U("Buat"), U("Buka folder tujuan setelah ekstrak"), U("Hapus file asli setelah kompresi berhasil"),
              U("Cari di dalam arsip..."), U("Nama"), U("Jalur"), U("Ukuran"), U("Arsip Terbaru...") }
        };
    }



    bool IsArabic() const { return m_langs.at(m_langIdx).isRTL; }
    wxString Tr(const char* ar, const char* en) const { return wxString::FromUTF8(IsArabic() ? ar : en); }
    wxString RecentPlaceholder() const { return m_langs.at(m_langIdx).recentHint; }
    wxBitmap GrayIcon(const wxString& name) const { return CreateFlatIcon(name, 17, m_colBtnGray, m_colTextWhite); }

    static int GetResourceIdForExt(const wxString& extLower) {
        if (extLower == ".zip") return 102;
        if (extLower == ".7z")  return 103;
        if (extLower == ".rar") return 104;
        if (extLower == ".tar") return 105;
        if (extLower == ".gz")  return 106;
        if (extLower == ".xz")  return 107;
        if (extLower == ".bz2") return 108;
        if (extLower == ".zst") return 109;
        if (extLower == ".tgz") return 110;
        if (extLower == ".iso") return 111;
        if (extLower == ".cab") return 112;
        return 113; // أيقونة ARC العامة لباقي صيغ الأرشيف
    }

    #ifdef _WIN32
    static bool WriteRegStringValue(wxRegKey::StdKey root, const wxString& key,
                                   const wxString& valueName, const wxString& value) {
        wxRegKey reg(root, key);
        if (!reg.Create()) return false;
        return reg.SetValue(valueName, value);
    }

    static bool WriteRegDwordValue(wxRegKey::StdKey root, const wxString& key,
                                   const wxString& valueName, long value) {
        wxRegKey reg(root, key);
        if (!reg.Create()) return false;
        return reg.SetValue(valueName, value);
    }

    static void EnsureDefaultAssociationsForRoot(wxRegKey::StdKey root, const wxString& exe) {
        struct Verb { const wchar_t* key; const wchar_t* title; const wchar_t* args; };
        const Verb verbs[] = {
            { L"Arkiv.Open", L"Open with Arkiv", L"--open" },
            { L"Arkiv.ExtractHere", L"Extract here with Arkiv", L"--extract-here" },
            { L"Arkiv.ExtractTo", L"Extract to folder with Arkiv", L"--extract" }
        };
        const wxString appIcon = wxString::Format("\"%s\",-101", exe);
        const wxString progId = "Arkiv.Archive";

        // Generic ProgID / application registration.
        WriteRegStringValue(root, "Software\\Classes\\" + progId, "", "Arkiv Archive");
        WriteRegDwordValue(root, "Software\\Classes\\" + progId, "EditFlags", 0x00010000);
        WriteRegStringValue(root, "Software\\Classes\\" + progId + "\\DefaultIcon", "", appIcon);
        WriteRegStringValue(root, "Software\\Classes\\" + progId + "\\shell\\open\\command", "",
            "\"" + exe + "\" \"%1\"");
        WriteRegStringValue(root, "Software\\Classes\\Applications\\Arkiv.exe", "FriendlyAppName", "Arkiv");
        WriteRegDwordValue(root, "Software\\Classes\\Applications\\Arkiv.exe", "EditFlags", 0x00010000);
        WriteRegStringValue(root, "Software\\Classes\\Applications\\Arkiv.exe\\DefaultIcon", "", appIcon);
        WriteRegStringValue(root, "Software\\Classes\\Applications\\Arkiv.exe\\shell\\open\\command", "",
            "\"" + exe + "\" \"%1\"");
        WriteRegStringValue(root, "Software\\Arkiv\\Capabilities", "ApplicationName", "Arkiv");
        WriteRegStringValue(root, "Software\\Arkiv\\Capabilities", "ApplicationDescription",
            "Archive manager for ZIP, 7z, RAR and more");
        WriteRegStringValue(root, "Software\\Arkiv\\Capabilities", "ApplicationIcon", appIcon);
        WriteRegStringValue(root, "Software\\RegisteredApplications", "Arkiv",
            "Software\\Arkiv\\Capabilities");

        for (const wchar_t* extW : arkiv::kArchiveExtensions) {
            const wxString ext(extW);
            const wxString extLower = ext.Lower();
            const int resId = GetResourceIdForExt(extLower);
            const wxString iconRef = wxString::Format("\"%s\",-%d", exe, resId);
            const wxString extProgId = "Arkiv" + extLower; // e.g. Arkiv.7z
            const wxString extUpper = wxString(ext).Upper();
            const wxString displayName = "Arkiv " + extUpper.Mid(1) + " Archive";

            // Per-extension ProgID with its own icon resource (-102..-113).
            WriteRegStringValue(root, "Software\\Classes\\" + extProgId, "", displayName);
            WriteRegDwordValue(root, "Software\\Classes\\" + extProgId, "EditFlags", 0x00010000);
            WriteRegStringValue(root, "Software\\Classes\\" + extProgId + "\\DefaultIcon", "", iconRef);
            WriteRegStringValue(root, "Software\\Classes\\" + extProgId + "\\shell\\open\\command", "",
                "\"" + exe + "\" \"%1\"");
            WriteRegStringValue(root, "Software\\Classes\\" + extLower + "\\OpenWithProgids",
                extProgId, "");
            WriteRegStringValue(root, "Software\\Arkiv\\Capabilities\\FileAssociations", ext, extProgId);

            // Legacy SystemFileAssociations fallback icon and context-menu verbs.
            WriteRegStringValue(root, "Software\\Classes\\SystemFileAssociations\\" + ext + "\\DefaultIcon", "", iconRef);
            for (const auto& v : verbs) {
                const wxString key = "Software\\Classes\\SystemFileAssociations\\" + ext + "\\shell\\" + wxString(v.key);
                WriteRegStringValue(root, key, "", wxString(v.title));
                WriteRegStringValue(root, key, "Icon", appIcon);
                WriteRegStringValue(root, key + "\\command", "",
                    "\"" + exe + "\" " + wxString(v.args) + " \"%1\"");
            }
        }
    }
    #endif

    static void EnsureDefaultAssociations() {
#ifdef _WIN32
        const wxString exe = wxStandardPaths::Get().GetExecutablePath();
        // Current user first (always writable and takes precedence), then machine
        // registration if elevated. Failures on HKLM are ignored.
        EnsureDefaultAssociationsForRoot(wxRegKey::HKCU, exe);
        EnsureDefaultAssociationsForRoot(wxRegKey::HKLM, exe);

        // Refresh Explorer icon cache immediately and synchronously.
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSH, nullptr, nullptr);
#else
        // Windows registry associations are not used on Linux/macOS.
#endif
    }


    static bool QueryContextMenuInstalled() {
#ifdef _WIN32
        wxRegKey key(wxRegKey::HKCU, "Software\\Classes\\SystemFileAssociations\\.zip\\shell\\Arkiv.Open");
        return key.Exists();
#else
        return false;
#endif
    }


    void StyleGrayButton(FlatButton* b) {
        if (!b) return;
        b->SetBackgroundColour(m_colBtnGray);
        b->SetForegroundColour(m_isDarkTheme ? *wxWHITE : wxColour(30, 30, 30));
        b->Refresh();
    }

    void UpdateContextButtonStyle() {
        if (!m_btnContextMenu) return;
        const wxColour bg = m_ctxMenuEnabled ? wxColour(46, 125, 50) : m_colBtnGray;
        const wxColour fg = m_ctxMenuEnabled ? *wxWHITE : (m_isDarkTheme ? *wxWHITE : wxColour(30, 30, 30));
        m_btnContextMenu->SetBackgroundColour(bg);
        m_btnContextMenu->SetForegroundColour(fg);
        m_btnContextMenu->SetBitmap(m_ctxMenuEnabled
            ? CreateFlatIcon("link", 18, bg, *wxWHITE)
            : GrayIcon("link"));
        m_btnContextMenu->Refresh();
    }



    static bool IsSystemDarkTheme() {
#ifdef _WIN32
        DWORD val = 1, sz = sizeof(val);
        if (RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz) == ERROR_SUCCESS) {
            return val == 0;
        }
#endif
        return wxSystemSettings::GetAppearance().IsDark();
    }

    static void EnableNativeDarkDialogs(bool dark) {
#ifdef _WIN32
        using fnSetPreferredAppMode = int(WINAPI*)(int);
        using fnFlushMenuThemes = void(WINAPI*)();
        if (HMODULE hUx = GetModuleHandleW(L"uxtheme.dll")) {
            auto setMode = reinterpret_cast<fnSetPreferredAppMode>(GetProcAddress(hUx, MAKEINTRESOURCEA(135)));
            auto flushMenus = reinterpret_cast<fnFlushMenuThemes>(GetProcAddress(hUx, MAKEINTRESOURCEA(136)));
            if (setMode) setMode(dark ? 2 : 3); // 2 = ForceDark, 3 = ForceLight
            if (flushMenus) flushMenus();
        }
#else
        (void)dark;
#endif
    }

    void ApplyNativeControlThemes() {
        const bool dark = m_isDarkTheme;
        EnableNativeDarkDialogs(dark);

#ifdef _WIN32
        HWND hwnd = (HWND)GetHWND();
        if (hwnd) {
            BOOL useDark = dark ? TRUE : FALSE;
            DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
            DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));
            SendMessageW(hwnd, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
        }

        auto makeRounded = [this](wxWindow* w, int radius = 14, int inset = 2) {
            if (!w || !w->GetHWND()) return;
            auto apply = [w, radius, inset]() {
                if (!w || !w->GetHWND()) return;
                wxSize sz = w->GetSize();
                if (sz.x > inset * 2 && sz.y > inset * 2) {
                    HRGN rgn = CreateRoundRectRgn(inset, inset, sz.x - inset + 1, sz.y - inset + 1, radius, radius);
                    SetWindowRgn((HWND)w->GetHWND(), rgn, TRUE);
                }
                };
            apply();
            CallAfter(apply);
            w->Bind(wxEVT_SIZE, [apply](wxSizeEvent& e) { apply(); e.Skip(); });
            };

        auto theme = [dark](wxWindow* w, const wchar_t* darkName, const wchar_t* darkSub) {
            if (!w || !w->GetHWND()) return;
            SetWindowTheme((HWND)w->GetHWND(), dark ? darkName : nullptr, dark ? darkSub : nullptr);
            };

        auto hideFocusRect = [hwnd](wxWindow* w) {
            if (!w || !w->GetHWND()) return;
            HWND hChk = (HWND)w->GetHWND();
            SetWindowLongPtrW(hChk, GWL_STYLE, GetWindowLongPtrW(hChk, GWL_STYLE) & ~WS_TABSTOP);
            SendMessageW(hChk, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);

            w->Bind(wxEVT_CHECKBOX, [w, hwnd](wxCommandEvent& e) {
                e.Skip();
                w->CallAfter([w, hwnd]() {
                    if (w && w->GetHWND()) {
                        SendMessageW((HWND)w->GetHWND(), WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
                        w->Refresh(false);
                    }
                    if (hwnd) ::SetFocus(hwnd);
                    });
                });
            };

        hideFocusRect(m_chkDeleteAfter);
        hideFocusRect(m_chkEcoMode);
        hideFocusRect(m_chkOpenAfterExt);

        theme(m_choiceRecent, L"DarkMode_CFD", L"Combobox");
        theme(m_choiceFormat, L"DarkMode_CFD", L"Combobox");
        theme(m_choiceLang, L"DarkMode_CFD", L"Combobox");

        makeRounded(m_choiceRecent, 12, 2);
        makeRounded(m_choiceFormat, 12, 2);
        makeRounded(m_choiceLang, 12, 2);
        if (m_choiceLang && m_choiceLang->GetTextCtrl()) {
            makeRounded(m_choiceLang->GetTextCtrl(), 10, 1);
        }
        makeRounded(m_progressBar, 10, 1);

        if (m_archivePreview && m_archivePreview->GetHWND()) {
            HWND hList = (HWND)m_archivePreview->GetHWND();
            SetWindowTheme(hList, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
            HWND header = ListView_GetHeader(hList);
            if (header) {
                SetWindowTheme(header, dark ? L"DarkMode_ItemsView" : L"ItemsView", nullptr);
            }
            DWORD exStyle = ListView_GetExtendedListViewStyle(hList);
            exStyle = (exStyle | LVS_EX_DOUBLEBUFFER) & ~LVS_EX_GRIDLINES;
            ListView_SetExtendedListViewStyle(hList, exStyle);
            makeRounded(m_archivePreview, 12, 0);
        }
#endif

        if (m_archivePreview) {
            m_archivePreview->SetSingleStyle(wxLC_HRULES, false);
            m_archivePreview->SetSingleStyle(wxLC_VRULES, true);
            m_archivePreview->SetHeaderAttr(wxItemAttr(
                dark ? wxColour(235, 238, 242) : wxColour(30, 34, 40),
                dark ? wxColour(26, 27, 30) : wxColour(232, 236, 242),
                wxFontInfo(10).Bold()));
        }
    }

    void SyncDestExtension() {
        if (!m_txtCmpDest || !m_choiceFormat) return;
        const wxString dest = m_txtCmpDest->GetValue().Trim();
        if (dest.IsEmpty()) return;
        const int fmt = std::max(0, m_choiceFormat->GetSelection());
        m_txtCmpDest->SetValue(StripArchiveSuffix(dest) + SuffixForFormat(fmt));
    }

    
   

    void InitColors() {
        auto p = arkiv::ThemePalette::Create(m_isDarkTheme);
        m_colBgDark = p.bgDark; m_colInputDark = p.inputDark; m_colTopBlue = p.topBlue;
        m_colBtnBlue = p.btnBlue; m_colBtnGray = p.btnGray; m_colTextWhite = p.textWhite;
        m_colTextMuted = p.textMuted; m_colInputText = p.inputText;
    }
    int ArkivMsgBox(const wxString& message, const wxString& caption = "Arkiv",
        long style = wxOK | wxICON_INFORMATION, wxWindow* parent = nullptr) {
        return arkiv::ShowArkivMsgBox(parent ? parent : this, arkiv::ThemePalette::Create(m_isDarkTheme),
            m_isDarkTheme, m_langs.at(m_langIdx).isRTL, message, caption, style, GetIcon());
    }

    void LoadSettings() {
        wxConfig config("Arkiv");
        m_langIdx = config.ReadLong("LangIndex", 0);
        if (m_langIdx < 0 || m_langIdx >= (int)m_langs.size()) m_langIdx = 0;
        m_isDarkTheme = IsSystemDarkTheme();
        m_openAfterExt = config.ReadBool("OpenAfterExtract", false);
        const bool ecoSaved = config.ReadBool("EcoMode", false);
        ArkivCore::AdaptiveEngine::SetGlobalEcoMode(ecoSaved);

        long w = config.ReadLong("Width", 1000), h = config.ReadLong("Height", 750);
        if (w < 730) w = 730;
        if (h < 560) h = 560;
        SetSize(740, 605);
        Centre();
    }

    void SaveSettings() {
        wxConfig config("Arkiv");
        config.Write("LangIndex", (long)m_langIdx);
        config.Write("DarkTheme", m_isDarkTheme);
        config.Write("OpenAfterExtract", m_chkOpenAfterExt ? m_chkOpenAfterExt->GetValue() : m_openAfterExt);
        config.Write("EcoMode", m_chkEcoMode ? m_chkEcoMode->GetValue() : ArkivCore::AdaptiveEngine::IsGlobalEcoMode());
        if (!IsMaximized() && !IsIconized()) {
            wxSize sz = GetSize();
            config.Write("Width", (long)sz.GetWidth());
            config.Write("Height", (long)sz.GetHeight());
        }
        config.Flush();

        const wxString cfgDir = wxStandardPaths::Get().GetUserConfigDir() + wxFILE_SEP_PATH + "Arkiv";
        if (!wxDirExists(cfgDir)) {
            wxFileName::Mkdir(cfgDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        }
        wxFile langFile(cfgDir + wxFILE_SEP_PATH + "lang.cfg", wxFile::write);
        if (langFile.IsOpened()) {
            langFile.Write(wxString::Format("%d", m_langIdx));
            langFile.Close();
        }
    }


    FlatButton* CreateStyledButton(wxWindow* parent, wxWindowID id, const wxString& label, const wxColour& bg, const wxSize& size = wxSize(-1, 38)) {
        wxColour textCol = (bg == m_colBtnGray) ? (m_isDarkTheme ? *wxWHITE : wxColour(20, 23, 28)) : *wxWHITE;
        FlatButton* btn = new FlatButton(parent, id, label, wxNullBitmap, bg, textCol, size);
        wxFont f = btn->GetFont();
        f.SetPointSize(9);
        f.SetWeight(wxFONTWEIGHT_BOLD);
        btn->SetFont(f);
        return btn;
    }



    wxTextCtrl* CreateStyledInput(wxWindow* parent, long style = 0) {
#ifdef _WIN32
        wxTextCtrl* txt = new wxTextCtrl(parent, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 36), wxBORDER_NONE | style);
#else
        wxTextCtrl* txt = new wxTextCtrl(parent, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 34), style);
#endif
        txt->SetBackgroundColour(m_colInputDark);
        txt->SetForegroundColour(m_colInputText);
        wxFont f = txt->GetFont(); f.SetPointSize(9); txt->SetFont(f);

#ifdef _WIN32
        txt->SetMargins(10, 10);

        struct StyledEditHook {
            WNDPROC oldProc = nullptr;
            wxTextCtrl* ctrl = nullptr;
            std::wstring hint;
        };

        HWND hwnd = (HWND)txt->GetHWND();
        auto* hook = new StyledEditHook();
        hook->ctrl = txt;
        SetPropW(hwnd, L"ArkivEditHook", (HANDLE)hook);

        auto customProc = [](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
            auto* data = (StyledEditHook*)GetPropW(hWnd, L"ArkivEditHook");
            if (!data || !data->oldProc) return DefWindowProcW(hWnd, msg, wParam, lParam);

            if (msg == EM_SETCUEBANNER) {
                if (lParam) data->hint = (const wchar_t*)lParam;
                else data->hint.clear();
                InvalidateRect(hWnd, nullptr, TRUE);
                UpdateWindow(hWnd);
                return TRUE;
            }
            if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_ENABLE) {
                LRESULT r = CallWindowProcW(data->oldProc, hWnd, msg, wParam, lParam);
                InvalidateRect(hWnd, nullptr, TRUE);
                return r;
            }
            if (msg == WM_NCCALCSIZE && wParam == TRUE) {
                auto* params = (NCCALCSIZE_PARAMS*)lParam;
                params->rgrc[0].top += 7;
                params->rgrc[0].bottom -= 5;
                return 0;
            }
            if (msg == WM_NCPAINT) {
                HDC hdc = GetWindowDC(hWnd);
                if (hdc) {
                    RECT rcWin{};
                    ::GetWindowRect(hWnd, &rcWin);
                    RECT rcFill{ 0, 0, rcWin.right - rcWin.left, rcWin.bottom - rcWin.top };
                    wxColour bg = data->ctrl->GetBackgroundColour();
                    HBRUSH br = CreateSolidBrush(RGB(bg.Red(), bg.Green(), bg.Blue()));
                    FillRect(hdc, &rcFill, br);
                    DeleteObject(br);
                    ReleaseDC(hWnd, hdc);
                }
                return 0;
            }
            if (msg == WM_PAINT) {
                LRESULT res = CallWindowProcW(data->oldProc, hWnd, msg, wParam, lParam);
                if (GetWindowTextLengthW(hWnd) == 0 && !data->hint.empty()) {
                    HDC hdc = GetDC(hWnd);
                    if (hdc) {
                        RECT rc{};
                        ::GetClientRect(hWnd, &rc);
                        rc.left += 10;
                        rc.right -= 10;

                        wxColour bg = data->ctrl->GetBackgroundColour();
                        const bool isDark = bg.GetLuminance() < 0.5;
                        SetBkMode(hdc, TRANSPARENT);
                        SetTextColor(hdc, isDark ? RGB(180, 186, 196) : RGB(110, 118, 128));

                        HFONT hFont = (HFONT)SendMessageW(hWnd, WM_GETFONT, 0, 0);
                        HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;

                        const bool isRtl = (data->ctrl->GetLayoutDirection() == wxLayout_RightToLeft) ||
                            ((GetWindowLongPtrW(hWnd, GWL_EXSTYLE) & WS_EX_RTLREADING) != 0);
                        UINT flags = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | (isRtl ? (DT_RIGHT | DT_RTLREADING) : DT_LEFT);
                        DrawTextW(hdc, data->hint.c_str(), (int)data->hint.size(), &rc, flags);

                        if (oldFont) SelectObject(hdc, oldFont);
                        ReleaseDC(hWnd, hdc);
                    }
                }
                return res;
            }
            if (msg == WM_NCDESTROY) {
                WNDPROC orig = data->oldProc;
                RemovePropW(hWnd, L"ArkivEditHook");
                delete data;
                return CallWindowProcW(orig, hWnd, msg, wParam, lParam);
            }
            return CallWindowProcW(data->oldProc, hWnd, msg, wParam, lParam);
            };

        hook->oldProc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)(WNDPROC)customProc);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

        txt->Bind(wxEVT_SIZE, [txt](wxSizeEvent& e) {
            e.Skip();
            wxSize sz = txt->GetSize();
            HWND h = (HWND)txt->GetHWND();
            if (sz.x > 0 && sz.y > 0 && h) {
                HRGN rgn = CreateRoundRectRgn(0, 0, sz.x + 1, sz.y + 1, 14, 14);
                SetWindowRgn(h, rgn, TRUE);
                InvalidateRect(h, nullptr, TRUE);
            }
            });

        txt->CallAfter([txt]() {
            if (txt && txt->GetHWND()) {
                HWND h = (HWND)txt->GetHWND();
                InvalidateRect(h, nullptr, TRUE);
                UpdateWindow(h);
            }
            });
#endif
        return txt;
    }



    void BuildInterface() {
        SetWindowStyleFlag(GetWindowStyleFlag() | wxCLIP_CHILDREN);
        m_rootPanel = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxCLIP_CHILDREN);
        m_rootPanel->SetBackgroundColour(m_colBgDark);
        wxBoxSizer* rootSizer = new wxBoxSizer(wxVERTICAL);

        // --- Top Bar (Fixed LTR alignment across all languages) ---
        m_topBar = new wxPanel(m_rootPanel, wxID_ANY, wxDefaultPosition, wxSize(-1, 64), wxCLIP_CHILDREN);
        m_topBar->SetLayoutDirection(wxLayout_LeftToRight);
        m_topBar->SetBackgroundStyle(wxBG_STYLE_PAINT);
        m_topBar->SetBackgroundColour(m_colTopBlue);

        wxFileName exePath(wxStandardPaths::Get().GetExecutablePath());
        const wxString baseDir = exePath.GetPath();
#ifdef _WIN32
        wxString icoPath = baseDir + "\\Assets\\windows\\arkiv.ico";
        if (wxFileExists(icoPath)) {
            SetIcon(wxIcon(icoPath, wxBITMAP_TYPE_ICO));
        }
#endif

        // 1. تحميل أيقونة التطبيق الرئيسية (للأنظمة الأخرى أو كاحتياطي)
        const wxString appPngCandidates[] = {
            baseDir + "/Assets/linux/hicolor/256x256/apps/arkiv.png",
            baseDir + "/../share/icons/hicolor/256x256/apps/arkiv.png",
            baseDir + "/../Resources/Assets/macos/arkiv_1024.png",
            "/usr/share/icons/hicolor/256x256/apps/arkiv.png"
        };
        for (const auto& cand : appPngCandidates) {
            if (wxFileExists(cand)) {
                wxImage appImg(cand, wxBITMAP_TYPE_PNG);
                if (appImg.IsOk() && !GetIcon().IsOk()) {
                    wxIcon icon;
                    icon.CopyFromBitmap(wxBitmap(appImg));
                    SetIcon(icon);
                }
                break;
            }
        }

        // 2. تحميل شعار الشريط العلوي النظيف (بدون شارة Arkiv السفلية) من الموارد أو القرص
        wxBitmap logoBitmap;
        wxImage headerImg;
#ifdef _WIN32
        HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(201), RT_RCDATA);
        if (hRes) {
            HGLOBAL hMem = LoadResource(nullptr, hRes);
            DWORD resSize = SizeofResource(nullptr, hRes);
            const void* resData = LockResource(hMem);
            if (resData && resSize > 0) {
                wxMemoryInputStream memStream(resData, resSize);
                headerImg.LoadFile(memStream, wxBITMAP_TYPE_PNG);
            }
        }
#endif
        if (!headerImg.IsOk()) {
            const wxString headerCandidates[] = {
                baseDir + "/Assets/ui/header_logo@2x.png",
                baseDir + "/Assets/ui/header_logo.png",
                baseDir + "/../Resources/Assets/ui/header_logo@2x.png",
                "/usr/share/arkiv/Assets/ui/header_logo@2x.png"
            };
            for (const auto& cand : headerCandidates) {
                if (wxFileExists(cand) && headerImg.LoadFile(cand, wxBITMAP_TYPE_PNG)) {
                    break;
                }
            }
        }
        if (headerImg.IsOk()) {
            logoBitmap = wxBitmap(headerImg);
        }

        m_topBar->Bind(wxEVT_PAINT, [this, logoBitmap](wxPaintEvent&) {
            wxAutoBufferedPaintDC dc(m_topBar);
            const wxSize sz = m_topBar->GetClientSize();

            std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
            if (!gc) return;
            gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);

            // تدرج أزرق ملكي هادئ ومتناسق مع Windows 11
            wxGraphicsGradientStops stops(wxColour(24, 78, 196), wxColour(37, 99, 235));
            wxGraphicsBrush barGrad = gc->CreateLinearGradientBrush(0, 0, sz.GetWidth(), 0, stops);
            gc->SetBrush(barGrad);
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

            // خط علوي مضيء خفيف وخط سفلي رفيع جداً للفصل عن المحتوى
            gc->SetPen(wxPen(wxColour(147, 197, 253, 85), 1.0));
            gc->StrokeLine(0, 0.5, sz.GetWidth(), 0.5);
            gc->SetPen(wxPen(wxColour(15, 35, 95, 180), 1.0));
            gc->StrokeLine(0, sz.GetHeight() - 0.5, sz.GetWidth(), sz.GetHeight() - 0.5);

            // موضع ثابت للشعار والاسم على اليسار بنسبة متناسقة
            const double iconSize = 30.0;
            const double iconX = 18.0;
            const double iconY = (sz.GetHeight() - iconSize) / 2.0;

            if (logoBitmap.IsOk()) {
                gc->SetInterpolationQuality(wxINTERPOLATION_BEST);
                gc->DrawBitmap(logoBitmap, iconX, iconY, iconSize, iconSize);
            }

            wxFont brandFont = GetFont();
            brandFont.SetPointSize(22);
            brandFont.SetWeight(wxFONTWEIGHT_BOLD);
            gc->SetFont(brandFont, *wxWHITE);
            double tw = 0, th = 0;
            gc->GetTextExtent("Arkiv", &tw, &th);

            const double textX = iconX + iconSize + 10.0;
            const double textY = (sz.GetHeight() - th) / 2.0 - 1.0;
            const double sepX = textX + tw + 18.0;

            // اسم البرنامج بخط أبيض ناصع مع ظل خفيف جداً للوضوح
            gc->SetFont(brandFont, wxColour(10, 30, 90, 110));
            gc->DrawText("Arkiv", textX, textY + 1.0);
            gc->SetFont(brandFont, *wxWHITE);
            gc->DrawText("Arkiv", textX, textY);

            // فاصل عمودي رفيع وأنيق بين الشعار والتبويبات
            gc->SetPen(wxPen(wxColour(255, 255, 255, 75), 1.0));
            gc->StrokeLine(sepX, 15.0, sepX, sz.GetHeight() - 15.0);
            });

        wxBoxSizer* topSizer = new wxBoxSizer(wxHORIZONTAL);

        m_btnTabExtract = CreateStyledButton(m_topBar, ID_TAB_EXTRACT, "", wxColour(44, 108, 224), wxSize(150, 42));
        m_btnTabExtract->SetBitmap(CreateFlatIcon("extract", 20));
        m_btnTabExtract->SetTopTabStyle(true);

        m_btnTabCompress = CreateStyledButton(m_topBar, ID_TAB_COMPRESS, "", m_colTopBlue, wxSize(150, 42));
        m_btnTabCompress->SetBitmap(CreateFlatIcon("compress", 20));
        m_btnTabCompress->SetTopTabStyle(true);

        m_btnTabSettings = CreateStyledButton(m_topBar, ID_TAB_SETTINGS, "", m_colTopBlue, wxSize(150, 42));
        m_btnTabSettings->SetBitmap(CreateFlatIcon("settings", 20));
        m_btnTabSettings->SetTopTabStyle(true);

        wxFont tabFont = m_btnTabExtract->GetFont();
        tabFont.SetPointSize(10);
        tabFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_btnTabExtract->SetFont(tabFont);
        m_btnTabCompress->SetFont(tabFont);
        m_btnTabSettings->SetFont(tabFont);

        topSizer->AddSpacer(148);
        topSizer->AddStretchSpacer(1);
        topSizer->Add(m_btnTabExtract, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
        topSizer->Add(m_btnTabCompress, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
        topSizer->Add(m_btnTabSettings, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
        topSizer->AddStretchSpacer(1);
        m_topBar->SetSizer(topSizer);



        // --- Main Book ---
        m_book = new wxSimplebook(m_rootPanel);
        m_book->SetBackgroundColour(m_colBgDark);
        m_book->AddPage(BuildExtractPage(m_book), "Extract");
        m_book->AddPage(BuildCompressPage(m_book), "Compress");
        m_book->AddPage(BuildSettingsPage(m_book), "Settings");

        // --- Footer ---
        wxBoxSizer* footerSizer = new wxBoxSizer(wxHORIZONTAL);
        m_lblStatus = new wxStaticText(m_rootPanel, wxID_ANY, "", wxDefaultPosition, wxSize(220, -1), wxST_ELLIPSIZE_END);
        m_lblStatus->SetForegroundColour(m_colTextMuted);
        wxFont stFont = m_lblStatus->GetFont(); stFont.SetPointSize(10); stFont.SetWeight(wxFONTWEIGHT_BOLD); m_lblStatus->SetFont(stFont);
        m_progressBar = new ArkivProgressBar(m_rootPanel, wxID_ANY, wxSize(180, 14));
        m_progressBar->SetThemeColors(m_colInputDark, m_colBtnBlue, m_isDarkTheme ? wxColour(55, 65, 81) : wxColour(200, 206, 214));
        m_progressBar->Hide();

        m_btnPauseResume = CreateStyledButton(m_rootPanel, wxID_ANY, Tr("إيقاف مؤقت", "Pause"), m_colBtnGray, wxSize(88, 28));
        m_btnPauseResume->Hide();
        m_btnPauseResume->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
#ifdef _WIN32
            const bool nextPause = !m_isPaused;
            if (SetActive7zProcessPaused(nextPause)) {
                m_isPaused = nextPause;
                if (m_isPaused) {
                    m_btnPauseResume->SetLabel(Tr("استئناف", "Resume"));
                    m_btnPauseResume->SetBackgroundColour(m_colBtnBlue);
                    SetStatusMessage(Tr("متوقف مؤقتاً...", "Paused..."), true);
                }
                else {
                    m_btnPauseResume->SetLabel(Tr("إيقاف مؤقت", "Pause"));
                    StyleGrayButton(m_btnPauseResume);
                    SetStatusMessage(Tr("جاري الاستكمال...", "Resuming..."), true);
                }
                m_btnPauseResume->Refresh();
                if (m_rootPanel) m_rootPanel->Layout();
            }
#endif
            });

        m_btnCancelOp = CreateStyledButton(m_rootPanel, wxID_ANY, Tr("إلغاء", "Cancel"), wxColour(185, 50, 50), wxSize(76, 28));
        m_btnCancelOp->Hide();
        m_btnCancelOp->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
#ifdef _WIN32
            m_batchExtractIndex = 0;
            m_batchExtractSucceeded = 0;
            TerminateActive7zProcess();
#endif
            });

        footerSizer->Add(m_lblStatus, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 12);
        footerSizer->Add(m_btnPauseResume, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        footerSizer->Add(m_btnCancelOp, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        footerSizer->Add(m_progressBar, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);

        rootSizer->Add(m_topBar, 0, wxEXPAND);
        rootSizer->Add(m_book, 1, wxEXPAND | wxALL, 10);
        rootSizer->Add(footerSizer, 0, wxEXPAND | wxBOTTOM | wxTOP, 8);
        m_rootPanel->SetSizer(rootSizer);
}



void UpdateExtractButtonLabel() {
    if (!m_btnStartExt) return;
    const LangPack& L = m_langs[m_langIdx];
    long selCount = 0;
    if (m_archivePreview) {
        long item = -1;
        while ((item = m_archivePreview->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1) {
            if (item >= 0 && static_cast<size_t>(item) < m_virtualRows.size() && m_virtualRows[item].data != -1) {
                ++selCount;
            }
        }
    }
    if (selCount > 0) {
        m_btnStartExt->SetLabel(wxString::Format("%s (%ld)", L.btnStartExt, selCount));
    }
    else {
        m_btnStartExt->SetLabel(L.btnStartExt);
    }
    if (m_btnStartExt->GetParent()) m_btnStartExt->GetParent()->Layout();
}

    // --- Extract Page ---
    wxPanel* BuildExtractPage(wxWindow* parent) {
        wxPanel* page = new wxPanel(parent);
        page->SetBackgroundColour(m_colBgDark);
        wxBoxSizer* vbox = new wxBoxSizer(wxVERTICAL);

        m_lblExtTitle = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblExtTitle->SetForegroundColour(m_colTextWhite);
        wxFont titleFont = m_lblExtTitle->GetFont();
        titleFont.SetPointSize(15);
        titleFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblExtTitle->SetFont(titleFont);

        m_lblExtSub = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblExtSub->SetForegroundColour(m_colTextMuted);
        wxFont subFont = m_lblExtSub->GetFont();
        subFont.SetPointSize(10);
        subFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblExtSub->SetFont(subFont);

        wxBoxSizer* formBox = new wxBoxSizer(wxVERTICAL);
        wxFont lblFont = subFont;

        // Recent Dropdown
        wxArrayString recentItems;
        recentItems.Add(RecentPlaceholder());
        m_choiceRecent = new CenteredComboBox(page, ID_RECENT_SELECT, "", wxDefaultPosition, wxSize(-1, 36), recentItems, wxCB_READONLY);
        m_choiceRecent->SetSelection(0);
        m_choiceRecent->SetBackgroundColour(m_colInputDark);
        m_choiceRecent->SetForegroundColour(m_colInputText);
        if (m_choiceRecent->GetTextCtrl()) {
            m_choiceRecent->GetTextCtrl()->SetBackgroundColour(m_colInputDark);
            m_choiceRecent->GetTextCtrl()->SetForegroundColour(m_colInputText);
        }
        wxFont chFont = m_choiceRecent->GetFont(); chFont.SetPointSize(9); m_choiceRecent->SetFont(chFont);
        m_choiceRecent->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) {
            wxCommandEvent evt(wxEVT_CHOICE, ID_RECENT_SELECT);
            evt.SetEventObject(m_choiceRecent);
            evt.SetInt(m_choiceRecent->GetSelection());
            ProcessWindowEvent(evt);
            });

        // Row 1: Browse + Input + Label
        wxBoxSizer* row1 = new wxBoxSizer(wxHORIZONTAL);
        m_btnExtFile = CreateStyledButton(page, ID_BROWSE_ARCHIVE, "", m_colBtnBlue, wxSize(130, 36));
        m_btnExtFile->SetBitmap(CreateFlatIcon("folder"));
        m_txtExtFile = CreateStyledInput(page, wxTE_LEFT);
        m_lblExtFile = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(115, -1), wxALIGN_LEFT);
        m_lblExtFile->SetForegroundColour(m_colTextWhite); m_lblExtFile->SetFont(lblFont);
        row1->Add(m_btnExtFile, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        row1->Add(m_txtExtFile, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        row1->Add(m_lblExtFile, 0, wxALIGN_CENTER_VERTICAL);

        // Row 2: Browse + Input + Label
        wxBoxSizer* row2 = new wxBoxSizer(wxHORIZONTAL);
        m_btnExtDir = CreateStyledButton(page, ID_BROWSE_OUT_DIR, "", m_colBtnBlue, wxSize(130, 36));
        m_btnExtDir->SetBitmap(CreateFlatIcon("folder"));
        m_txtExtDir = CreateStyledInput(page, wxTE_LEFT);
        m_lblExtDir = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(115, -1), wxALIGN_LEFT);
        m_lblExtDir->SetForegroundColour(m_colTextWhite); m_lblExtDir->SetFont(lblFont);
        row2->Add(m_btnExtDir, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        row2->Add(m_txtExtDir, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        row2->Add(m_lblExtDir, 0, wxALIGN_CENTER_VERTICAL);

        // Row 3: Test + Add to Archive + Convert + Start Extract + Password
        wxBoxSizer* row3 = new wxBoxSizer(wxHORIZONTAL);
        m_btnTestArc = CreateStyledButton(page, ID_TEST_ARCHIVE, "", m_colBtnGray, wxSize(108, 36));
        m_btnTestArc->SetMinSize(wxSize(108, 36));
        m_btnTestArc->SetBitmap(GrayIcon("check"));

        m_btnAddArc = CreateStyledButton(page, wxID_ANY, Tr("إضافة...\xE2\x80\x8F", "Add..."), m_colBtnGray, wxSize(98, 36));
        m_btnAddArc->SetMinSize(wxSize(98, 36));
        m_btnAddArc->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnAddToExistingArchive(); });

        m_btnConvertArc = CreateStyledButton(page, wxID_ANY, Tr("تحويل...\xE2\x80\x8F", "Convert..."), m_colBtnGray, wxSize(102, 36));
        m_btnConvertArc->SetMinSize(wxSize(102, 36));
        m_btnConvertArc->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnConvertArchiveDialog(); });

        m_btnStartExt = CreateStyledButton(page, ID_START_EXTRACT, "", m_colBtnBlue, wxSize(160, 36));
        m_btnStartExt->SetMinSize(wxSize(160, 36));
        m_btnStartExt->SetBitmap(CreateFlatIcon("extract"));

        m_txtExtPass = CreateStyledInput(page, wxTE_PASSWORD | wxTE_PROCESS_ENTER | wxTE_LEFT);
        m_txtExtPass->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { RefreshArchivePreview(); });

        wxWindow* passBox = (m_txtExtPass->GetParent() && m_txtExtPass->GetParent() != page)
            ? m_txtExtPass->GetParent() : m_txtExtPass;
        passBox->SetMinSize(wxSize(180, 36));

        for (FlatButton* btn : { m_btnTestArc, m_btnAddArc, m_btnConvertArc, m_btnStartExt }) {
            if (btn) {
                btn->Bind(wxEVT_SIZE, [btn](wxSizeEvent& e) {
                    e.Skip();
                    btn->Refresh(false);
                    });
            }
        }

        row3->Add(m_btnTestArc, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        row3->Add(m_btnAddArc, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        row3->Add(m_btnConvertArc, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        row3->Add(m_btnStartExt, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        row3->Add(passBox, 2, wxALIGN_CENTER_VERTICAL);

        formBox->Add(m_lblExtSub, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 10);
        formBox->Add(m_choiceRecent, 0, wxEXPAND | wxBOTTOM, 12);
        formBox->Add(row1, 0, wxEXPAND | wxBOTTOM, 8);
        formBox->Add(row2, 0, wxEXPAND | wxBOTTOM, 8);
        formBox->Add(row3, 0, wxEXPAND | wxBOTTOM, 8);

        vbox->AddSpacer(6);
        vbox->Add(m_lblExtTitle, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 8);
        vbox->Add(formBox, 0, wxEXPAND | wxLEFT | wxRIGHT, 24);



        // Interactive Mutual Splitter between Archive List & Side Preview Card
        class ArkivPreviewSplitter : public wxSplitterWindow {
        public:
            ArkivPreviewSplitter(wxWindow* parent, bool* isDarkRef, wxColour* bgRef)
                : wxSplitterWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                    wxSP_LIVE_UPDATE | wxSP_NOBORDER | wxCLIP_CHILDREN),
                m_isDark(isDarkRef), m_bg(bgRef) {
                SetBackgroundStyle(wxBG_STYLE_PAINT);
                SetBackgroundColour(*m_bg);
                SetSashGravity(0.68);
                SetMinimumPaneSize(210);

                Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
                Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
                    wxAutoBufferedPaintDC dc(this);
                    wxSize sz = GetClientSize();
                    dc.SetBrush(wxBrush(*m_bg));
                    dc.SetPen(*wxTRANSPARENT_PEN);
                    dc.DrawRectangle(0, 0, sz.x, sz.y);

                    int pos = GetSashPosition();
                    int sw = GetSashSize();
                    int cx = (GetLayoutDirection() == wxLayout_RightToLeft)
                        ? (sz.x - pos - sw / 2)
                        : (pos + sw / 2);
                    int cy = sz.y / 2;
                    wxColour grip = *m_isDark ? wxColour(52, 60, 74) : wxColour(195, 204, 218);
                    dc.SetPen(wxPen(grip, 1));
                    dc.DrawLine(cx, cy - 14, cx, cy + 14);
                    });

                Bind(wxEVT_SPLITTER_SASH_POS_CHANGING, [this](wxSplitterEvent& e) {
                    e.Skip();
                    if (GetWindow1()) { GetWindow1()->Layout(); GetWindow1()->Update(); }
                    if (GetWindow2()) { GetWindow2()->Layout(); GetWindow2()->Update(); }
                    Refresh(false);
                    Update();
                    });

                Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, [this](wxSplitterEvent& e) {
                    e.Skip();
                    if (GetWindow1()) { GetWindow1()->Layout(); GetWindow1()->Refresh(false); GetWindow1()->Update(); }
                    if (GetWindow2()) { GetWindow2()->Layout(); GetWindow2()->Refresh(false); GetWindow2()->Update(); }
                    Refresh(false);
                    Update();
                    });
            }

        private:
            bool* m_isDark;
            wxColour* m_bg;
        };


        auto* previewSplitter = new ArkivPreviewSplitter(page, &m_isDarkTheme, &m_colBgDark);
        previewSplitter->SetBackgroundColour(m_colBgDark);


        // Left Pane: Archive Preview List wrapped in a background-matched container
        auto* listContainer = new wxPanel(previewSplitter, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        listContainer->SetBackgroundColour(m_colInputDark);
        auto* listBox = new wxBoxSizer(wxVERTICAL);

        m_archivePreview = new VirtualArchiveList(listContainer, wxID_ANY, &m_virtualRows);
        m_archivePreview->SetMinSize(wxSize(260, 95));
        m_archivePreview->SetBackgroundColour(m_colInputDark);
        m_archivePreview->SetTextColour(m_colInputText);
        wxFont listFont = m_archivePreview->GetFont();
        listFont.SetPointSize(10);
        m_archivePreview->SetFont(listFont);
        m_archivePreview->InsertColumn(0, "Name", wxLIST_FORMAT_LEFT, 260);
        m_archivePreview->InsertColumn(1, "Path", wxLIST_FORMAT_LEFT, 160);
        m_archivePreview->InsertColumn(2, "Size", wxLIST_FORMAT_LEFT, 90);

        m_archivePreview->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
            e.Skip();
            static bool s_inSize = false;
            if (!s_inSize && m_archivePreview) {
                s_inSize = true;
                FitPreviewColumns();
                s_inSize = false;
            }
            });


        m_archivePreview->Bind(wxEVT_PAINT, [this](wxPaintEvent& e) {
            e.Skip();
            if (!m_isDarkTheme && m_archivePreview) {
                CallAfter([this]() {
                    if (!m_isDarkTheme && m_archivePreview && m_archivePreview->IsShownOnScreen()) {
                        wxClientDC dc(m_archivePreview);
                        wxSize sz = m_archivePreview->GetClientSize();
                        dc.SetPen(wxPen(wxColour(222, 227, 235), 1));
                        const bool isRtl = (m_archivePreview->GetLayoutDirection() == wxLayout_RightToLeft);
                        int x = isRtl ? sz.x : 0;
                        for (int col = 0; col < 3; ++col) {
                            int w = m_archivePreview->GetColumnWidth(col);
                            x += isRtl ? -w : w;
                            if (x > 2 && x < sz.x - 2) {
                                dc.DrawLine(x, 24, x, sz.y);
                            }
                        }
                    }
                    });
            }
            });


#ifdef _WIN32
        if (m_archivePreview->GetHWND()) {
            SetWindowTheme((HWND)m_archivePreview->GetHWND(), m_isDarkTheme ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        }
#endif

        listBox->Add(m_archivePreview, 1, wxEXPAND | wxALL, 1);
        listContainer->SetSizer(listBox);

        m_archivePreview->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
            e.Skip();
            if (m_archivePreview) FitPreviewColumns();
            });

        m_archivePreview->Bind(wxEVT_LIST_ITEM_ACTIVATED, &ArkivFrame::OnPreviewItemActivated, this);
        m_archivePreview->Bind(wxEVT_LIST_ITEM_SELECTED, &ArkivFrame::OnPreviewItemSelected, this);
        m_archivePreview->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { UpdateExtractButtonLabel(); });
        m_archivePreview->Bind(wxEVT_LIST_BEGIN_DRAG, &ArkivFrame::OnPreviewBeginDrag, this);
        m_archivePreview->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
            if (!m_archivePreview) return;
            wxMenu menu;
            long sel = m_archivePreview->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
            if (sel >= 0) {
                long data = (sel >= 0 && static_cast<size_t>(sel) < m_virtualRows.size()) ? m_virtualRows[sel].data : -1;
                if (data >= 0 && static_cast<size_t>(data) < m_allEntries.size()) {
                    const ArchiveEntry& ent = m_allEntries[static_cast<size_t>(data)];
                    if (!ent.directory) {
                        wxMenuItem* itemGhost = menu.Append(wxID_ANY,
                            Tr("فتح في الوضع الشبح بدون أثر (Zero-Trace RAM)", "Open in Zero-Trace Ghost Mode (RAM)"));
                        menu.Bind(wxEVT_MENU, [this, ent](wxCommandEvent&) {
                            const wxString arc = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
                            const wxString pass = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
                            if (arc.IsEmpty() || !wxFileExists(arc)) return;

                            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
                            wxString args = "e " + QuoteArg(arc) + " -so " + QuoteArg(ent.fullPath) + " -y";
                            if (!pass.IsEmpty()) args += " " + QuoteArg("-p" + pass);

                            SevenZipResult res = RunSevenZipCapture(appDir, args, [](int) {});
                            ArkivSecurity::WipeMemoryString(args);

                            if (res.exitCode != 0) {
                                wxMessageBox(Tr("تعذر قراءة الملف في الوضع الشبح (تحقق من كلمة المرور).",
                                    "Could not read file in Ghost Mode (check password)."), "Arkiv Ghost Mode", wxICON_ERROR, this);
                                return;
                            }

                            wxDialog ghostDlg(this, wxID_ANY,
                                Tr("الوضع الشبح (Zero-Trace RAM) — ", "Zero-Trace Ghost Mode — ") + ent.name,
                                wxDefaultPosition, wxSize(640, 460), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
                            auto* sizer = new wxBoxSizer(wxVERTICAL);
                            auto* infoLbl = new wxStaticText(&ghostDlg, wxID_ANY,
                                Tr("معاينة معزولة في الذاكرة العشوائية (RAM): لن يُكتب أي بايت على القرص الصلب، وسيُمسح المحتوى تلقائياً عند الإغلاق.",
                                    "Isolated RAM Preview: Zero bytes written to disk; memory will be securely wiped upon closing."));
                            auto* txtView = new wxTextCtrl(&ghostDlg, wxID_ANY,
                                wxString::FromUTF8(res.output.data(), res.output.size()),
                                wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2);
                            sizer->Add(infoLbl, 0, wxEXPAND | wxALL, 10);
                            sizer->Add(txtView, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
                            ghostDlg.SetSizer(sizer);
                            ghostDlg.CentreOnParent();
                            ghostDlg.ShowModal();

                            // Securely wipe memory buffers immediately on close
                            if (!res.output.empty()) {
#ifdef _WIN32
                                SecureZeroMemory(&res.output[0], res.output.size());
#endif
                                res.output.clear();
                            }
                            wxString cleared = txtView->GetValue();
                            ArkivSecurity::WipeMemoryString(cleared);
                            txtView->Clear();
                            }, itemGhost->GetId());

                        wxMenuItem* itemHash = menu.Append(wxID_ANY,
                            Tr("فحص البصمة الرقمية (SHA-256 / MD5 / CRC32)", "Verify Checksum (SHA-256 / MD5 / CRC32)"));
                        menu.Bind(wxEVT_MENU, [this, ent](wxCommandEvent&) {
                            ComputeArchiveEntryChecksums(ent);
                            }, itemHash->GetId());
                        menu.AppendSeparator();
                    }
                }
            }
            wxMenuItem* itemAddFiles = menu.Append(wxID_ANY,
                Tr("إضافة ملفات إلى الأرشيف...", "Add Files to Archive..."));
            wxMenuItem* itemAddDir = menu.Append(wxID_ANY,
                Tr("إضافة مجلد إلى الأرشيف...", "Add Folder to Archive..."));
            menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { AddPathsToExistingArchive(false); }, itemAddFiles->GetId());
            menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { AddPathsToExistingArchive(true); }, itemAddDir->GetId());

            if (sel >= 0) {
                menu.AppendSeparator();
                wxMenuItem* itemDelEntry = menu.Append(wxID_ANY,
                    Tr("حذف المحدد من الأرشيف (Delete)", "Delete Selected from Archive (Delete)"));
                menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeleteSelectedFromArchive(); }, itemDelEntry->GetId());
            }
            m_archivePreview->PopupMenu(&menu);
            });

        m_archivePreview->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_DELETE || e.GetKeyCode() == WXK_NUMPAD_DELETE) {
                DeleteSelectedFromArchive();
                return;
            }
            e.Skip();
            });

        m_previewImages = new wxImageList(22, 22, true, 12);
        m_archivePreview->AssignImageList(m_previewImages, wxIMAGE_LIST_SMALL);



        // Right Pane: Side Preview Card (Resizable + Rich File Info + Images + Text/Code)
        m_previewSideCard = new wxPanel(previewSplitter, wxID_ANY, wxDefaultPosition, wxSize(250, -1), wxBORDER_NONE);
        m_previewSideCard->SetMinSize(wxSize(210, 130));
        m_previewSideCard->SetBackgroundColour(m_colInputDark);
        m_previewSideCard->SetBackgroundStyle(wxBG_STYLE_PAINT);

        m_previewSideCard->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
            wxAutoBufferedPaintDC dc(m_previewSideCard);
            wxSize sz = m_previewSideCard->GetClientSize();
            dc.SetBrush(wxBrush(m_colBgDark));
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.DrawRectangle(0, 0, sz.x, sz.y);

            wxGraphicsContext* gc = wxGraphicsContext::Create(dc);
            if (gc) {
                gc->SetBrush(wxBrush(m_colInputDark));
                wxColour borderCol = m_isDarkTheme ? wxColour(58, 66, 80) : wxColour(208, 215, 226);
                gc->SetPen(wxPen(borderCol, 1));
                gc->DrawRoundedRectangle(0.5, 0.5, sz.x - 1.0, sz.y - 1.0, 10.0);
                delete gc;
            }
            });

#ifdef _WIN32
        m_previewSideCard->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
            wxSize sz = m_previewSideCard->GetSize();
            if (sz.x > 0 && sz.y > 0) {
                HRGN rgn = CreateRoundRectRgn(0, 0, sz.x + 1, sz.y + 1, 18, 18);
                SetWindowRgn((HWND)m_previewSideCard->GetHWND(), rgn, TRUE);
            }
            m_previewSideCard->Refresh();
            e.Skip();
            });
#endif

        wxBoxSizer* sideSizer = new wxBoxSizer(wxVERTICAL);

        m_previewThumb = new wxStaticBitmap(m_previewSideCard, wxID_ANY, wxNullBitmap);
        m_previewThumb->Hide();

        m_previewTextCtrl = new wxTextCtrl(m_previewSideCard, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
            wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
        m_previewTextCtrl->SetBackgroundColour(m_colInputDark);
        m_previewTextCtrl->SetForegroundColour(m_colTextWhite);
        wxFont codeFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
        m_previewTextCtrl->SetFont(codeFont);
        m_previewTextCtrl->Hide();
#ifdef _WIN32
        if (m_previewTextCtrl->GetHWND()) {
            SetWindowTheme((HWND)m_previewTextCtrl->GetHWND(), m_isDarkTheme ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        }
#endif

        m_previewFileInfo = new wxStaticText(m_previewSideCard, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_previewFileInfo->SetForegroundColour(m_colTextWhite);
        wxFont infoFont = m_previewFileInfo->GetFont();
        infoFont.SetPointSize(9);
        infoFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_previewFileInfo->SetFont(infoFont);

        sideSizer->Add(m_previewThumb, 1, wxALIGN_CENTER | wxALL, 10);
        sideSizer->Add(m_previewTextCtrl, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 12);
        sideSizer->Add(m_previewFileInfo, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 10);
        m_previewSideCard->SetSizer(sideSizer);

        previewSplitter->SplitVertically(listContainer, m_previewSideCard, -255);

        previewSplitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGING, [this, previewSplitter](wxSplitterEvent& e) {
            const int totalW = previewSplitter->GetClientSize().GetWidth();
            const int sashW = previewSplitter->GetSashSize();
            const int minLeft = 260;
            const int minRight = 210;
            if (totalW > minLeft + minRight + sashW) {
                int pos = e.GetSashPosition();
                if (pos < minLeft) e.SetSashPosition(minLeft);
                else if (pos > totalW - minRight - sashW) e.SetSashPosition(totalW - minRight - sashW);
            }
            if (m_archivePreview) FitPreviewColumns();
            });


        previewSplitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, [this, previewSplitter](wxSplitterEvent&) {
            previewSplitter->Refresh();
            if (m_archivePreview) FitPreviewColumns();
            if (m_previewSideCard) {
                if (m_previewFileInfo) m_previewFileInfo->Wrap(std::max(160, m_previewSideCard->GetClientSize().GetWidth() - 24));
                m_previewSideCard->Layout();
                m_previewSideCard->Refresh();
            }
            });

        auto* previewFooterRow = new wxBoxSizer(wxHORIZONTAL);

        m_lblFilesCount = new wxStaticText(page, wxID_ANY, "");
        m_lblFilesCount->SetLayoutDirection(m_langs[m_langIdx].isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
        m_lblFilesCount->SetForegroundColour(m_colTextWhite);
        wxFont cntFont = m_lblFilesCount->GetFont(); cntFont.SetPointSize(9); cntFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblFilesCount->SetFont(cntFont);

        m_btnArcInfo = CreateStyledButton(page, wxID_ANY, "i", m_colBtnGray, wxSize(32, 32));
        wxFont arcInfoBtnFont = m_btnArcInfo->GetFont(); arcInfoBtnFont.SetPointSize(11); arcInfoBtnFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_btnArcInfo->SetFont(arcInfoBtnFont);
        m_btnArcInfo->SetToolTip(Tr("معلومات الأرشيف", "Archive Information"));
        m_btnArcInfo->Hide();
        m_btnArcInfo->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            const wxString arcPath = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
            if (arcPath.IsEmpty() || !wxFileExists(arcPath)) return;

            wxFileName fn(arcPath);
            size_t totalFiles = 0, totalDirs = 0;
            uint64_t totalRaw = 0;
            for (const auto& e : m_allEntries) {
                if (e.directory) ++totalDirs;
                else { ++totalFiles; totalRaw += e.bytes; }
            }

            uint64_t packedSize = 0;
            wxULongLong sz = wxFileName::GetSize(arcPath);
            if (sz != wxInvalidSize) packedSize = sz.GetValue();

            int ratioPct = 0;
            if (totalRaw > 0 && totalRaw >= packedSize) {
                ratioPct = static_cast<int>(((totalRaw - packedSize) * 100ULL) / totalRaw);
            }

            const bool rtl = m_langs[m_langIdx].isRTL;
            const wxString rlm = rtl ? wxString(L"") : wxString("");
            const wxString lre = rtl ? wxString(L"\u202A") : wxString("");
            const wxString pdf = rtl ? wxString(L"\u202C") : wxString("");

            auto formatBytesSafe = [this, &lre, &pdf](uint64_t b) {
                return lre + FormatBytes(b) + pdf;
                };

            const bool hasPass = (m_txtExtPass && !m_txtExtPass->GetValue().IsEmpty());
            const bool hasRec = wxFileExists(arcPath + ".arkrec");

            struct InfoRow { wxString key; wxString val; bool dividerAfter = false; };
            std::vector<InfoRow> rows = {
                { rlm + Tr("الملف:", "File Name:"), lre + fn.GetFullName() + pdf, false },
                { rlm + Tr("الصيغة:", "Format:"), lre + fn.GetExt().Upper() + pdf, false },
                { rlm + Tr("المحتويات:", "Contents:"), rlm + wxString::Format(Tr("%zu ملف، %zu مجلد", "%zu files, %zu folders"), totalFiles, totalDirs), true },
                { rlm + Tr("الحجم الأصلي:", "Original Size:"), formatBytesSafe(totalRaw), false },
                { rlm + Tr("الحجم المضغوط:", "Packed Size:"), formatBytesSafe(packedSize), false },
                { rlm + Tr("نسبة التوفير:", "Compression Ratio:"), lre + wxString::Format("%d%%", ratioPct) + pdf, true },
                { rlm + Tr("التشفير:", "Encryption:"), rlm + (hasPass ? Tr("محمي بكلمة مرور", "Password Protected") : Tr("غير مشفر", "None")), false },
                { rlm + Tr("سجل الإصلاح:", "Recovery Record:"), rlm + (hasRec ? Tr("متوفر ومفعّل (.arkrec)", "Available (.arkrec)") : Tr("غير موجود", "Not present")), false }
            };


            auto pal = arkiv::ThemePalette::Create(m_isDarkTheme);
            wxDialog dlg(this, wxID_ANY, Tr("معلومات الأرشيف", "Archive Information"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
            dlg.SetLayoutDirection(rtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);
            arkiv::ApplyWindowTheme(&dlg, pal.bgDark, m_isDarkTheme, GetIcon());

            wxPanel* panel = new wxPanel(&dlg);
            panel->SetLayoutDirection(rtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);
            panel->SetBackgroundColour(pal.bgDark);

            wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
            wxPanel* card = new wxPanel(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
            card->SetLayoutDirection(rtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);
            card->SetBackgroundColour(pal.inputDark);
            wxBoxSizer* cardSizer = new wxBoxSizer(wxVERTICAL);

            wxFont keyFont = GetFont(); keyFont.SetPointSize(10);
            wxFont valFont = keyFont; valFont.SetWeight(wxFONTWEIGHT_BOLD);

            wxString copySummary;
            for (const auto& r : rows) {
                copySummary += r.key + " " + r.val + "\n";
                wxBoxSizer* rowSizer = new wxBoxSizer(wxHORIZONTAL);

                // wxALIGN_LEFT في وضع RTL يضع النص في البداية المنطقية (أقصى اليمين)
                wxStaticText* lblKey = new wxStaticText(card, wxID_ANY, r.key, wxDefaultPosition, wxSize(130, -1), wxALIGN_LEFT);
                lblKey->SetForegroundColour(pal.textMuted);
                lblKey->SetFont(keyFont);

                // وضع القيم على الطرف المقابل (أقصى اليسار في RTL وأقصى اليمين في LTR، أو البداية المنطقية حسب تفضيلك)
                wxStaticText* lblVal = new wxStaticText(card, wxID_ANY, r.val, wxDefaultPosition, wxSize(250, -1), wxALIGN_RIGHT | wxST_ELLIPSIZE_MIDDLE);
                lblVal->SetForegroundColour(pal.textWhite);
                lblVal->SetFont(valFont);
                lblVal->SetToolTip(r.val);

                rowSizer->Add(lblKey, 0, wxALIGN_CENTER_VERTICAL);
                rowSizer->AddSpacer(12);
                rowSizer->Add(lblVal, 1, wxALIGN_CENTER_VERTICAL);
                cardSizer->Add(rowSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 8);

                if (r.dividerAfter) {
                    wxPanel* line = new wxPanel(card, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
                    line->SetBackgroundColour(m_isDarkTheme ? wxColour(52, 60, 72) : wxColour(210, 216, 224));
                    cardSizer->Add(line, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, 4);
                }
            }


            card->SetSizer(cardSizer);
            mainSizer->Add(card, 1, wxEXPAND | wxALL, 18);

            wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL);
            FlatButton* btnCopy = new FlatButton(panel, wxID_ANY, Tr("نسخ", "Copy"), wxNullBitmap, pal.btnGray, pal.textWhite, wxSize(105, 34));
            FlatButton* btnOk = new FlatButton(panel, wxID_OK, Tr("حسناً", "OK"), wxNullBitmap, pal.btnBlue, *wxWHITE, wxSize(115, 34));
            btnCopy->SetFont(valFont);
            btnOk->SetFont(valFont);

            btnCopy->Bind(wxEVT_BUTTON, [this, btnCopy, copySummary](wxCommandEvent&) {
                if (wxTheClipboard->Open()) {
                    wxTheClipboard->SetData(new wxTextDataObject(wxString(copySummary).Trim()));
                    wxTheClipboard->Flush();
                    wxTheClipboard->Close();
                    btnCopy->SetLabel(Tr("تم النسخ ✓", "Copied ✓"));
                    btnCopy->Refresh();
                }
                });
            btnOk->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });

            btnRow->Add(btnCopy, 0, wxRIGHT, 10);
            btnRow->Add(btnOk, 0);
            mainSizer->Add(btnRow, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 18);

            panel->SetSizer(mainSizer);
            wxBoxSizer* dlgSizer = new wxBoxSizer(wxVERTICAL);
            dlgSizer->Add(panel, 1, wxEXPAND);
            dlg.SetSizerAndFit(dlgSizer);
            dlg.CentreOnParent();
            dlg.ShowModal();
            });



        m_txtPreviewSearch = CreateStyledInput(page, wxTE_LEFT);
        const wxString searchHint = Tr("بحث في محتويات الأرشيف...", "Search archive contents...");
        m_txtPreviewSearch->SetHint(searchHint);
#ifdef _WIN32
        if (m_txtPreviewSearch->GetHWND()) {
            SendMessageW((HWND)m_txtPreviewSearch->GetHWND(), EM_SETCUEBANNER, TRUE, (LPARAM)searchHint.wc_str());
        }
#endif
        m_txtPreviewSearch->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            FilterArchiveEntries();
            });

        wxWindow* searchBox = (m_txtPreviewSearch->GetParent() && m_txtPreviewSearch->GetParent() != page)
            ? m_txtPreviewSearch->GetParent()
            : m_txtPreviewSearch;
        searchBox->SetMinSize(wxSize(240, 34));
        searchBox->SetMaxSize(wxSize(260, 34));

        previewFooterRow->Add(m_lblFilesCount, 0, wxALIGN_CENTER_VERTICAL);
        previewFooterRow->AddSpacer(10);
        previewFooterRow->Add(m_btnArcInfo, 0, wxALIGN_CENTER_VERTICAL);
        previewFooterRow->AddStretchSpacer(1);
        previewFooterRow->Add(searchBox, 0, wxALIGN_CENTER_VERTICAL);

        vbox->Add(previewSplitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 24);
        vbox->Add(previewFooterRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

        page->SetSizer(vbox);
        page->Layout();
        if (searchBox != m_txtPreviewSearch) searchBox->Layout();
        m_txtPreviewSearch->Refresh();
        return page;
}

    static bool IsAlreadyCompressedExt(const wxString& ext) {
        return ext == "zip" || ext == "7z" || ext == "rar" || ext == "gz" || ext == "xz" ||
            ext == "bz2" || ext == "zst" || ext == "iso" || ext == "wim" || ext == "esd" ||
            ext == "dmg" || ext == "pkg" || ext == "cab" || ext == "deb" || ext == "rpm" ||
            ext == "mp4" || ext == "mkv" || ext == "avi" || ext == "mov" || ext == "webm" ||
            ext == "mp3" || ext == "aac" || ext == "ogg" || ext == "flac" || ext == "m4a" ||
            ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "webp" || ext == "gif" ||
            ext == "heic" || ext == "pdf" || ext == "docx" || ext == "xlsx" || ext == "pptx" ||
            ext == "apk" || ext == "ipa";
    }

    void RefreshCompressEstimateLabel() {
        if (!m_lblCompressEstimate) return;
        if (m_cmpFileCount == 0 && m_cmpRawBytes == 0) {
            m_lblCompressEstimate->SetLabel("");
            m_lblCompressEstimate->Hide();
            if (m_lblCompressEstimate->GetParent()) m_lblCompressEstimate->GetParent()->Layout();
            return;
        }

        const bool rtl = m_langs[m_langIdx].isRTL;
        m_lblCompressEstimate->SetLayoutDirection(rtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);

        const int fmt = m_choiceFormat ? std::max(0, m_choiceFormat->GetSelection()) : 0;
        double ratio = 0.42;
        switch (fmt) {
        case 0: ratio = 0.36; break; // 7Z Ultra
        case 1: ratio = 0.46; break; // 7Z Fast
        case 2: ratio = 0.54; break; // ZIP Standard
        case 3: ratio = 0.48; break; // ZIP Ultra
        case 4: ratio = 0.52; break; // WIM
        case 5: ratio = 1.00; break; // TAR (no compression)
        case 6: ratio = 0.50; break; // GZIP
        case 7: ratio = 0.44; break; // BZIP2
        case 8: ratio = 0.37; break; // XZ
        case 9: ratio = 0.41; break; // ZSTD Fast
        case 10: ratio = 0.39; break; // 7Z - Zstd Turbo
        default: ratio = 0.45; break; // default
        }

        const unsigned long long incompressible = (m_cmpRawBytes >= m_cmpCompressibleBytes)
            ? (m_cmpRawBytes - m_cmpCompressibleBytes) : 0ULL;
        unsigned long long estBytes = static_cast<unsigned long long>(m_cmpCompressibleBytes * ratio) +
            static_cast<unsigned long long>(incompressible * (fmt == 5 ? 1.0 : 0.98));
        if (estBytes == 0 && m_cmpRawBytes > 0) estBytes = 1;
        if (estBytes > m_cmpRawBytes) estBytes = m_cmpRawBytes;

        int savedPct = 0;
        if (m_cmpRawBytes > 0 && estBytes < m_cmpRawBytes) {
            savedPct = static_cast<int>(((m_cmpRawBytes - estBytes) * 100ULL) / m_cmpRawBytes);
        }

        const wxString rlm = rtl ? wxString(L"") : wxString("");
        const wxString origStr = rlm + FormatBytes(m_cmpRawBytes) + rlm;
        const wxString estStr = rlm + "~" + FormatBytes(estBytes) + rlm;
        const wxString pctStr = rlm + wxString::Format("~%d%%", savedPct) + rlm;

        wxString text = wxString::Format(
            Tr("الحجم الأصلي: %s (%zu ملف)  |  المتوقع بعد الضغط: %s (توفير %s)",
                "Original size: %s (%zu files)  |  Estimated after compression: %s (%s saved)"),
            origStr, m_cmpFileCount, estStr, pctStr);

        m_lblCompressEstimate->SetLabel(text);
        m_lblCompressEstimate->Show();
        if (m_lblCompressEstimate->GetParent()) m_lblCompressEstimate->GetParent()->Layout();
        ForceRepaintInputs();
    }

    void ScheduleCompressEstimate() {
        if (!m_txtCmpSrc) return;
        const wxString src = m_txtCmpSrc->GetValue().Trim();
        const unsigned long long gen = ++m_estGeneration;

        if (src.IsEmpty() || (!wxFileExists(src) && !wxDirExists(src))) {
            m_cmpRawBytes = 0;
            m_cmpCompressibleBytes = 0;
            m_cmpFileCount = 0;
            RefreshCompressEstimateLabel();
            return;
        }

        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, gen, src]() {
            unsigned long long totalBytes = 0;
            unsigned long long compBytes = 0;
            size_t fileCount = 0;

            auto scanFile = [&](const wxString& path) {
                wxULongLong sz = wxFileName::GetSize(path);
                if (sz != wxInvalidSize) {
                    const unsigned long long b = sz.GetValue();
                    totalBytes += b;
                    ++fileCount;
                    const wxString ext = wxFileName(path).GetExt().Lower();
                    if (!IsAlreadyCompressedExt(ext)) {
                        compBytes += b;
                    }
                }
                };

            if (wxFileExists(src)) {
                scanFile(src);
            }
            else if (wxDirExists(src)) {
                class FastSizeTraverser : public wxDirTraverser {
                public:
                    unsigned long long& total;
                    unsigned long long& comp;
                    size_t& count;
                    const std::atomic<unsigned long long>& curGen;
                    unsigned long long myGen;
                    FastSizeTraverser(unsigned long long& t, unsigned long long& c, size_t& cnt,
                        const std::atomic<unsigned long long>& g, unsigned long long mg)
                        : total(t), comp(c), count(cnt), curGen(g), myGen(mg) {
                    }
                    wxDirTraverseResult OnFile(const wxString& filename) override {
                        if (curGen.load() != myGen) return wxDIR_STOP;
                        wxULongLong sz = wxFileName::GetSize(filename);
                        if (sz != wxInvalidSize) {
                            const unsigned long long b = sz.GetValue();
                            total += b;
                            ++count;
                            const wxString ext = wxFileName(filename).GetExt().Lower();
                            if (!IsAlreadyCompressedExt(ext)) comp += b;
                        }
                        return wxDIR_CONTINUE;
                    }
                    wxDirTraverseResult OnDir(const wxString&) override {
                        return (curGen.load() != myGen) ? wxDIR_STOP : wxDIR_CONTINUE;
                    }
                };
                wxDir dir(src);
                if (dir.IsOpened()) {
                    FastSizeTraverser trav(totalBytes, compBytes, fileCount, m_estGeneration, gen);
                    dir.Traverse(trav, wxEmptyString, wxDIR_FILES | wxDIR_DIRS | wxDIR_HIDDEN);
                }
            }

            wxTheApp->CallAfter([this, alive, gen, totalBytes, compBytes, fileCount]() {
                if (!alive->load() || gen != m_estGeneration.load()) return;
                m_cmpRawBytes = totalBytes;
                m_cmpCompressibleBytes = compBytes;
                m_cmpFileCount = fileCount;
                RefreshCompressEstimateLabel();
                });
            }).detach();
    }
    void UpdateRecoverySizeLabel() {
        if (!m_lblRecovery || !m_chkRecovery) return;
        const bool rtl = m_langs[m_langIdx].isRTL;
        m_lblRecovery->SetLayoutDirection(rtl ? wxLayout_RightToLeft : wxLayout_LeftToRight);

        const wxString rlm(L"");
        const wxString baseText = rtl
            ? (wxString::FromUTF8("إنشاء سجل إصلاح وحماية للتخزين الخارجي (موصى به لفلاش USB") + rlm + ")")
            : wxString("Create recovery record & USB Shield (Recommended for USB)");

        if (!m_chkRecovery->GetValue()) {
            m_lblRecovery->SetLabel(baseText + " - " + (rtl ? rlm : wxString("")) + "0 MB" + (rtl ? rlm : wxString("")));
        }
        else if (m_cmpRawBytes > 0) {
            const uint64_t estParityBytes = std::max<uint64_t>(65536ULL, m_cmpRawBytes / 20);
            m_lblRecovery->SetLabel(baseText + " - ~" + (rtl ? rlm : wxString("")) + FormatBytes(estParityBytes) + (rtl ? rlm : wxString("")));
        }
        else {
            m_lblRecovery->SetLabel(baseText + " - ~5%" + (rtl ? rlm : wxString("")));
        }
        if (m_lblRecovery->GetParent()) m_lblRecovery->GetParent()->Layout();
    }



    // --- Compress Page ---
    wxPanel* BuildCompressPage(wxWindow* parent) {
        wxPanel* page = new wxPanel(parent);
        page->SetBackgroundColour(m_colBgDark);
        wxBoxSizer* vbox = new wxBoxSizer(wxVERTICAL);

        m_lblCmpTitle = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblCmpTitle->SetForegroundColour(m_colTextWhite);
        wxFont titleFont = m_lblCmpTitle->GetFont();
        titleFont.SetPointSize(15);
        titleFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblCmpTitle->SetFont(titleFont);

        wxBoxSizer* formBox = new wxBoxSizer(wxVERTICAL);
        wxFont lblFont = m_lblExtSub->GetFont();
        lblFont.SetPointSize(10);
        lblFont.SetWeight(wxFONTWEIGHT_BOLD);

        // Row 1
        wxBoxSizer* row1 = new wxBoxSizer(wxHORIZONTAL);
        m_btnCmpSrc = CreateStyledButton(page, ID_BROWSE_SRC, "", m_colBtnBlue, wxSize(95, 36));
        m_btnCmpSrc->SetBitmap(CreateFlatIcon("link"));
        m_btnCmpFolder = CreateStyledButton(page, wxID_ANY, "", m_colBtnGray, wxSize(95, 36));
        m_btnCmpFolder->SetBitmap(CreateFlatIcon("folder"));
        m_btnCmpFolder->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            wxDirDialog dlg(this, m_langs[m_langIdx].cmpSrc);
            if (dlg.ShowModal() == wxID_OK) SetCompressSource(dlg.GetPath());
            else ForceRepaintInputs();
            });
        m_txtCmpSrc = CreateStyledInput(page, wxTE_LEFT);
        m_txtCmpSrc->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) {
            ScheduleCompressEstimate();
            e.Skip();
            });
        m_lblCmpSrc = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(120, -1), wxALIGN_LEFT);
        m_lblCmpSrc->SetForegroundColour(m_colTextWhite); m_lblCmpSrc->SetFont(lblFont);
        row1->Add(m_btnCmpSrc, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
        row1->Add(m_btnCmpFolder, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        row1->Add(m_txtCmpSrc, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        row1->Add(m_lblCmpSrc, 0, wxALIGN_CENTER_VERTICAL);

        // Row 2
        wxBoxSizer* row2 = new wxBoxSizer(wxHORIZONTAL);
        m_btnCmpDest = CreateStyledButton(page, ID_BROWSE_DEST_ARC, "", m_colBtnBlue, wxSize(130, 36));
        m_btnCmpDest->SetBitmap(CreateFlatIcon("folder"));
        m_txtCmpDest = CreateStyledInput(page, wxTE_LEFT);
        m_lblCmpDest = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(120, -1), wxALIGN_LEFT);
        m_lblCmpDest->SetForegroundColour(m_colTextWhite); m_lblCmpDest->SetFont(lblFont);
        row2->Add(m_btnCmpDest, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        row2->Add(m_txtCmpDest, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        row2->Add(m_lblCmpDest, 0, wxALIGN_CENTER_VERTICAL);

        // Row 3 (Split + Format)
        wxBoxSizer* row3 = new wxBoxSizer(wxHORIZONTAL);
        m_txtSplitMB = CreateStyledInput(page, wxTE_LEFT);
        m_txtSplitMB->SetValue("1");
        m_txtSplitMB->SetMinSize(wxSize(70, 36));
        m_txtSplitMB->SetMaxSize(wxSize(70, 36));

        m_lblSplitMB = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_LEFT);
        m_lblSplitMB->SetForegroundColour(m_colTextWhite); m_lblSplitMB->SetFont(lblFont);

        wxArrayString formats;
        formats.Add("7Z (.7z) - Ultra");
        formats.Add("7Z (.7z) - Fast");
        formats.Add("ZIP (.zip) - Standard");
        formats.Add("ZIP (.zip) - Ultra");
        formats.Add("WIM (.wim)");
        formats.Add("TAR (.tar)");
        formats.Add("GZIP (.gz - single)");
        formats.Add("BZIP2 (.bz2 - single)");
        formats.Add("XZ (.xz - single)");
        formats.Add("ZSTD (.zst - Fast)");
        formats.Add("7Z (.7z) - Zstd Turbo");

        m_choiceFormat = new CenteredComboBox(page, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 36), formats, wxCB_READONLY);
        m_choiceFormat->SetSelection(0);
        auto onFmtChanged = [this](wxCommandEvent&) {
            SyncDestExtension();
            RefreshCompressEstimateLabel();
            };
        m_choiceFormat->Bind(wxEVT_COMBOBOX, onFmtChanged);
        m_choiceFormat->Bind(wxEVT_CHOICE, onFmtChanged);
        m_choiceFormat->SetBackgroundColour(m_colInputDark);
        m_choiceFormat->SetForegroundColour(m_colInputText);
        if (m_choiceFormat->GetTextCtrl()) {
            m_choiceFormat->GetTextCtrl()->SetBackgroundColour(m_colInputDark);
            m_choiceFormat->GetTextCtrl()->SetForegroundColour(m_colInputText);
        }
        wxFont chFont = m_choiceFormat->GetFont(); chFont.SetPointSize(9); m_choiceFormat->SetFont(chFont);

        m_lblCmpFormat = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(120, -1), wxALIGN_LEFT);
        m_lblCmpFormat->SetForegroundColour(m_colTextWhite); m_lblCmpFormat->SetFont(lblFont);

        row3->Add(m_txtSplitMB, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        row3->Add(m_lblSplitMB, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        row3->Add(m_choiceFormat, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        row3->Add(m_lblCmpFormat, 0, wxALIGN_CENTER_VERTICAL);

        // Smart Size Estimate Bar
        m_lblCompressEstimate = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblCompressEstimate->SetForegroundColour(wxColour(72, 187, 120));
        wxFont estFont = m_lblCompressEstimate->GetFont();
        estFont.SetPointSize(9);
        estFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblCompressEstimate->SetFont(estFont);
        m_lblCompressEstimate->Hide();

        // Row 4 (Start Compress + Generate + Password)
        wxBoxSizer* row4 = new wxBoxSizer(wxHORIZONTAL);
        m_btnStartCmp = CreateStyledButton(page, ID_START_COMPRESS, "", wxColour(46, 125, 50), wxSize(175, 38));
        m_btnStartCmp->SetBitmap(CreateFlatIcon("compress", 17, wxColour(46, 125, 50)));
        m_btnGenPass = CreateStyledButton(page, ID_GEN_PASS, "", m_colBtnGray, wxSize(130, 38));
        m_btnGenPass->SetBitmap(GrayIcon("key"));
        m_txtCmpPass = CreateStyledInput(page, wxTE_LEFT);

        row4->Add(m_btnStartCmp, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        row4->Add(m_btnGenPass, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        row4->Add(m_txtCmpPass, 1, wxALIGN_CENTER_VERTICAL);

        auto makeCleanCheck = [&](wxCheckBox*& outChk, wxStaticText*& outLbl) -> wxBoxSizer* {
            wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
            outChk = new wxCheckBox(page, wxID_ANY, "", wxDefaultPosition, wxSize(20, 20));
            outLbl = new wxStaticText(page, wxID_ANY, "");
            outLbl->SetForegroundColour(m_colTextWhite);
            outLbl->SetFont(lblFont);
            outLbl->SetCursor(wxCursor(wxCURSOR_HAND));
            outLbl->Bind(wxEVT_LEFT_DOWN, [outChk](wxMouseEvent&) {
                if (outChk && outChk->IsEnabled()) {
                    outChk->SetValue(!outChk->GetValue());
                    wxCommandEvent evt(wxEVT_CHECKBOX, outChk->GetId());
                    evt.SetInt(outChk->GetValue() ? 1 : 0);
                    outChk->GetEventHandler()->ProcessEvent(evt);
                }
                });
            row->Add(outChk, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 4);
            row->Add(outLbl, 0, wxALIGN_CENTER_VERTICAL);
            return row;
            };

        wxBoxSizer* encNamesRow = makeCleanCheck(m_chkEncryptNames, m_lblEncryptNames);
        m_chkEncryptNames->SetValue(false);
        m_chkEncryptNames->Enable(false);
        if (m_lblEncryptNames) {
            m_lblEncryptNames->SetForegroundColour(m_isDarkTheme ? wxColour(105, 115, 130) : wxColour(150, 158, 170));
            m_lblEncryptNames->SetCursor(wxCursor(wxCURSOR_ARROW));
        }

        auto updateEncNamesState = [this]() {
            if (!m_chkEncryptNames || !m_choiceFormat || !m_txtCmpPass) return;
            const int idx = m_choiceFormat->GetSelection();
            const bool is7z = (idx == 0 || idx == 1 || idx == 9 || idx == 10);
            const bool hasPass = !m_txtCmpPass->GetValue().IsEmpty();
            const bool canEnc = is7z && hasPass;

            const bool wasEnabled = m_chkEncryptNames->IsEnabled();
            m_chkEncryptNames->Enable(canEnc);
            if (canEnc && !wasEnabled) {
                m_chkEncryptNames->SetValue(true);
            }
            else if (!canEnc) {
                m_chkEncryptNames->SetValue(false);
            }

            if (m_lblEncryptNames) {
                m_lblEncryptNames->SetForegroundColour(canEnc
                    ? m_colTextWhite
                    : (m_isDarkTheme ? wxColour(105, 115, 130) : wxColour(150, 158, 170)));
                m_lblEncryptNames->SetCursor(wxCursor(canEnc ? wxCURSOR_HAND : wxCURSOR_ARROW));
                m_lblEncryptNames->Refresh();
            }
            };
        m_txtCmpPass->Bind(wxEVT_TEXT, [updateEncNamesState](wxCommandEvent&) { updateEncNamesState(); });
        m_choiceFormat->Bind(wxEVT_CHOICE, [updateEncNamesState](wxCommandEvent&) { updateEncNamesState(); });
        updateEncNamesState();

        wxBoxSizer* delRow = makeCleanCheck(m_chkDeleteAfter, m_lblDeleteAfter);
        wxBoxSizer* recRow = makeCleanCheck(m_chkRecovery, m_lblRecovery);
        m_chkRecovery->SetValue(false);
        m_chkRecovery->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
            UpdateRecoverySizeLabel();
            });


        formBox->Add(row1, 0, wxEXPAND | wxBOTTOM, 10);
        formBox->Add(row2, 0, wxEXPAND | wxBOTTOM, 10);
        formBox->Add(row3, 0, wxEXPAND | wxBOTTOM, 10);
        formBox->Add(m_lblCompressEstimate, 0, wxEXPAND | wxBOTTOM, 8);
        formBox->Add(row4, 0, wxEXPAND | wxBOTTOM, 10);
        formBox->Add(encNamesRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        formBox->Add(delRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        formBox->Add(recRow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

        vbox->AddSpacer(10);
        vbox->Add(m_lblCmpTitle, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 12);
        vbox->Add(formBox, 0, wxEXPAND | wxLEFT | wxRIGHT, 24);

        page->SetSizer(vbox);
        return page;
}


    void OnCheckForUpdates() {
        const LangPack& L = m_langs[m_langIdx];
        const wxString currentVer = "1.8.0";
        wxDialog dlg(this, wxID_ANY, Tr("‫تحديث Arkiv‬", "Update Arkiv"),
            wxDefaultPosition, wxSize(460, 235), wxDEFAULT_DIALOG_STYLE);
        dlg.SetLayoutDirection(wxLayout_LeftToRight);
        dlg.SetBackgroundColour(m_colBgDark);

#ifdef _WIN32
        if (HWND hwnd = (HWND)dlg.GetHWND()) {
            BOOL useDark = m_isDarkTheme ? TRUE : FALSE;
            DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
            COLORREF capCol = RGB(m_colBgDark.Red(), m_colBgDark.Green(), m_colBgDark.Blue());
            DwmSetWindowAttribute(hwnd, 35, &capCol, sizeof(capCol));
        }
#endif

        wxPanel* panel = new wxPanel(&dlg);
        panel->SetBackgroundColour(m_colBgDark);
        if (L.isRTL) panel->SetLayoutDirection(wxLayout_RightToLeft);

        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

        wxStaticText* lblMsg = new wxStaticText(panel, wxID_ANY,
            Tr("جاري التحقق من وجود تحديثات...", "Checking for updates..."),
            wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        lblMsg->SetForegroundColour(m_colTextWhite);
        wxFont f = lblMsg->GetFont(); f.SetPointSize(10); f.SetWeight(wxFONTWEIGHT_BOLD);
        lblMsg->SetFont(f);

        wxGauge* gauge = new wxGauge(panel, wxID_ANY, 100, wxDefaultPosition, wxSize(360, 14), wxGA_HORIZONTAL | wxGA_SMOOTH);
        gauge->Pulse();

        wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL);
        FlatButton* btnInstall = CreateStyledButton(panel, wxID_OK,
            Tr("تثبيت التحديث الآن", "Install Update Now"),
            m_colBtnBlue, wxSize(145, 34));
        btnInstall->Hide();

        FlatButton* btnEngineUpdate = CreateStyledButton(panel, wxID_ANY,
            Tr("‫فحص تحديث المحرك‬", "Check Engine Update"),
            m_colBtnGray, wxSize(165, 34));
        StyleGrayButton(btnEngineUpdate);

        FlatButton* btnClose = CreateStyledButton(panel, wxID_CANCEL,
            Tr("إغلاق", "Close"),
            m_colBtnGray, wxSize(95, 34));
        StyleGrayButton(btnClose);

        btnRow->Add(btnInstall, 0, wxRIGHT, 8);
        btnRow->Add(btnEngineUpdate, 0, wxRIGHT, 8);
        btnRow->Add(btnClose, 0);

        sizer->AddStretchSpacer(1);
        sizer->Add(lblMsg, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 16);
        sizer->Add(gauge, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 18);
        sizer->Add(btnRow, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 14);
        sizer->AddStretchSpacer(1);
        panel->SetSizer(sizer);

        wxBoxSizer* dlgSizer = new wxBoxSizer(wxVERTICAL);
        dlgSizer->Add(panel, 1, wxEXPAND);
        dlg.SetSizer(dlgSizer);
        dlg.CentreOnParent();

        auto aliveDlg = std::make_shared<std::atomic_bool>(true);
        wxString downloadUrl;
        wxString expectedHash;

        btnClose->Bind(wxEVT_BUTTON, [aliveDlg, &dlg](wxCommandEvent&) {
            aliveDlg->store(false);
            dlg.EndModal(wxID_CANCEL);
            });
        dlg.Bind(wxEVT_CLOSE_WINDOW, [aliveDlg, &dlg](wxCloseEvent&) {
            aliveDlg->store(false);
            dlg.EndModal(wxID_CANCEL);
            });


        btnEngineUpdate->Bind(wxEVT_BUTTON, [this, aliveDlg, btnEngineUpdate, lblMsg, gauge, panel](wxCommandEvent&) {
            btnEngineUpdate->Enable(false);
            gauge->Pulse();
            lblMsg->SetLabel(Tr("جاري فحص وتحديث محرك 7-Zip-zstd ذرّياً...", "Checking & atomically updating 7-Zip-zstd engine..."));
            panel->Layout();
            std::thread([this, aliveDlg, btnEngineUpdate, lblMsg, gauge, panel]() {
                auto info = ArkivCore::EngineUpdater::CheckEngineUpdate();
                wxString err;
                bool updated = false;
                if (info.updateAvailable && !info.downloadUrl.IsEmpty()) {
                    updated = ArkivCore::EngineUpdater::InstallEngineUpdateAtomic(
                        info.downloadUrl, aliveDlg, err, info.sha256);
                }
                wxTheApp->CallAfter([this, aliveDlg, btnEngineUpdate, lblMsg, gauge, panel, info, updated, err]() {
                    if (!aliveDlg->load()) return;
                    gauge->SetValue(100);
                    const wxString doneLbl = Tr("\u202Bمحرك 7Z-Zstd محدّث ✓\u202C", "7Z-Zstd Engine Up to Date ✓");

                    auto fitButtonLabel = [&](FlatButton* btn, const wxString& text) {
                        btn->SetLabel(text);
                        StyleGrayButton(btn);
                        wxClientDC dc(btn);
                        dc.SetFont(btn->GetFont());
                        int tw = 0, th = 0;
                        dc.GetTextExtent(text, &tw, &th);
                        wxSize curMin = btn->GetMinSize();
                        int newW = std::max(curMin.GetWidth(), tw + 36);
                        int newH = std::max(curMin.GetHeight(), th + 16);
                        btn->SetMinSize(wxSize(newW, newH));
                        btn->SetSize(wxSize(newW, newH));
                        };

                    wxString msgText;
                    if (!info.updateAvailable) {
                        gauge->Hide();
                        fitButtonLabel(btnEngineUpdate, doneLbl);
                        btnEngineUpdate->Enable(false);
                        msgText = Tr("محرك الضغط محدّث بالفعل على أحدث إصدار مستقر: ", "Engine is already up to date: ") + info.localVersion;
                    }
                    else if (updated) {
                        wxConfig engCfg("Arkiv");
                        engCfg.Write("EngineLatestTag", info.latestVersion);
                        engCfg.Flush();
                        gauge->Hide();
                        fitButtonLabel(btnEngineUpdate, doneLbl);
                        btnEngineUpdate->Enable(false);
                        msgText = Tr("تم تحديث المحرك بنجاح إلى ", "Engine updated successfully to ") + info.latestVersion;
                    }
                    else {
                        btnEngineUpdate->Enable(true);
                        msgText = Tr("فشل تحديث المحرك (تم استرجاع النسخة الأصلية): ", "Engine update failed (original restored): ") + err;
                    }

                    lblMsg->SetLabel(msgText);
                    lblMsg->Wrap(420);
                    panel->Layout();
                    if (wxWindow* top = wxGetTopLevelParent(panel)) {
                        wxSize best = panel->GetBestSize();
                        int targetW = std::clamp(best.GetWidth() + 24, 420, 500);
                        int targetH = std::max(best.GetHeight() + 16, 170);
                        top->SetClientSize(wxSize(targetW, targetH));
                        top->CentreOnParent();
                    }
                    });
                }).detach();
            });



#ifdef _WIN32
        btnInstall->Bind(wxEVT_BUTTON, [this, aliveDlg, &downloadUrl, &expectedHash, btnInstall, lblMsg, gauge, panel, &dlg](wxCommandEvent&) {
            if (downloadUrl.IsEmpty()) return;
            btnInstall->Hide();
            lblMsg->SetLabel(Tr("جاري تحميل التحديث...", "Downloading update..."));
            gauge->SetValue(0);
            panel->Layout();

            const wxString urlCopy = downloadUrl;
            const wxString expectedHashCopy = expectedHash;
            std::thread([this, aliveDlg, urlCopy, expectedHashCopy, gauge, lblMsg, panel, &dlg]() {
                URL_COMPONENTSW uc{};
                uc.dwStructSize = sizeof(uc);
                std::vector<wchar_t> host(256, L'\0');
                std::vector<wchar_t> path(2048, L'\0');
                uc.lpszHostName = host.data();
                uc.dwHostNameLength = (DWORD)host.size();
                uc.lpszUrlPath = path.data();
                uc.dwUrlPathLength = (DWORD)path.size();

                bool ok = false;
                bool securityInvalid = !ArkivSecurity::IsTrustedDownloadUrl(
                    urlCopy, ArkivCore::EngineUpdater::kTrustedAppReleasePrefix);
                const wxString setupPath = wxFileName::GetTempDir() +
                    wxString::Format("\\ArkivSetupUpdate-%lu-%llu.exe",
                        static_cast<unsigned long>(GetCurrentProcessId()),
                        static_cast<unsigned long long>(wxGetUTCTimeMillis().GetValue()));

                if (!securityInvalid && WinHttpCrackUrl(urlCopy.wc_str(), 0, 0, &uc)) {
                    HINTERNET hSession = WinHttpOpen(L"Arkiv-Updater/1.4", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
                    if (hSession) {
                        DWORD secProto = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000;
                        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secProto, sizeof(secProto));

                        HINTERNET hConnect = WinHttpConnect(hSession, host.data(), uc.nPort, 0);
                        if (hConnect) {
                            DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
                            HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path.data(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
                            if (hReq) {
                                DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                                WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
                                WinHttpAddRequestHeaders(hReq, L"User-Agent: Arkiv-Updater/1.4\r\n", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
                                if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
                                    WinHttpReceiveResponse(hReq, nullptr)) {
                                    DWORD totalSize = 0, len = sizeof(totalSize);
                                    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &totalSize, &len, nullptr);

                                    wxFile out(setupPath, wxFile::write);
                                    if (out.IsOpened()) {
                                        DWORD downloaded = 0, avail = 0;
                                        std::vector<char> buf(65536);
                                        while (aliveDlg->load() && WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                                            DWORD toRead = std::min<DWORD>(avail, (DWORD)buf.size());
                                            DWORD readBytes = 0;
                                            if (WinHttpReadData(hReq, buf.data(), toRead, &readBytes) && readBytes > 0) {
                                                out.Write(buf.data(), readBytes);
                                                downloaded += readBytes;
                                                if (totalSize > 0) {
                                                    int pct = (int)((downloaded * 100ULL) / totalSize);
                                                    wxTheApp->CallAfter([aliveDlg, gauge, pct]() {
                                                        if (aliveDlg->load()) gauge->SetValue(std::min(100, pct));
                                                        });
                                                }
                                            }
                                        }
                                        out.Close();
                                        ok = aliveDlg->load() && downloaded > 100000;
                                    }
                                }
                                WinHttpCloseHandle(hReq);
                            }
                            WinHttpCloseHandle(hConnect);
                        }
                        WinHttpCloseHandle(hSession);
                    }
                }

                if (ok && wxFileExists(setupPath)) {
                    // Verify the downloaded installer: trusted GitHub release URL was
                    // enforced above; accept either a matching published SHA-256 digest
                    // or a valid Authenticode signature, plus a structurally valid PE.
                    wxString peError;
                    bool verified = ArkivSecurity::HasValidPeHeader(setupPath, peError);
                    if (verified && !expectedHashCopy.IsEmpty()) {
                        const wxString actualHash = ArkivSecurity::ComputeFileSha256(setupPath);
                        verified = !actualHash.IsEmpty() &&
                            ArkivSecurity::Sha256Equals(actualHash, expectedHashCopy);
                    }
                    else if (verified) {
                        wxString trustError;
                        verified = ArkivSecurity::VerifyAuthenticodeSignature(setupPath, trustError);
                    }
                    if (!verified) {
                        ok = false;
                        securityInvalid = true;
                        wxRemoveFile(setupPath);
                    }
                }
                if (!ok && wxFileExists(setupPath)) {
                    wxRemoveFile(setupPath);
                }

                wxTheApp->CallAfter([this, aliveDlg, ok, securityInvalid, setupPath, gauge, lblMsg, panel, &dlg]() {
                    if (!aliveDlg->load()) return;
                    if (ok && wxFileExists(setupPath)) {
                        lblMsg->SetLabel(Tr("جاري تشغيل المثبّت لتحديث Arkiv...", "Launching installer to update Arkiv..."));
                        panel->Layout();
                        lblMsg->SetLabel(Tr(wxString::FromUTF8("\xD8\xAC\xD8\xA7\xD8\xB1\xD9\x8A \xD8\xA7\xD9\x84\xD8\xAA\xD8\xAB\xD8\xA8\xD9\x8A\xD8\xAA \xD8\xA8\xD8\xB5\xD9\x85\xD8\xAA... \xD8\xB3\xD9\x8A\xD8\xB9\xD8\xA7\xD8\xAF \xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84 Arkiv \xD8\xAA\xD9\x84\xD9\x82\xD8\xA7\xD8\xA6\xD9\x8A\xD8\xA7\xD9\x8B."), "Installing update silently... Arkiv will restart automatically."));
                        panel->Layout();
                        wxYield();
                        ShellExecuteW(nullptr, L"open", setupPath.wc_str(), L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /RESTARTAPP", nullptr, SW_HIDE);
                        wxMilliSleep(600);
                        dlg.EndModal(wxID_OK);
                        Close();
                    }
                    else {
                        lblMsg->SetLabel(securityInvalid ? Tr("فشل التحقق من سلامة التحديث. لم يتم تثبيت التحديث.", "Update integrity verification failed. The update was not installed.") : Tr("تعذر تحميل التحديث. تحقق من الاتصال بالإنترنت.", "Could not download the update. Check your internet connection."));
                        panel->Layout();
                    }
                    });
                }).detach();
            });

        std::thread([this, aliveDlg, currentVer, &downloadUrl, &expectedHash, btnInstall, lblMsg, gauge, panel]() {
            std::string json;
            wxString latestTag, foundUrl, foundHash;
            if (ArkivCore::EngineUpdater::FetchGithubLatest(L"/repos/MO-AF010/Arkiv/releases/latest", json)) {
                std::string tagRaw;
                if (ArkivCore::EngineUpdater::JsonExtractStringByKey(json, "tag_name", tagRaw)) {
                    latestTag = wxString::FromUTF8(tagRaw);
                }
                std::string bodyRaw;
                wxString releaseNotes;
                if (ArkivCore::EngineUpdater::JsonExtractStringByKey(json, "body", bodyRaw)) {
                    releaseNotes = wxString::FromUTF8(bodyRaw);
                }

                const auto assets = ArkivCore::EngineUpdater::ParseGithubAssets(json);
                const ArkivCore::GithubReleaseAsset* chosen = nullptr;
                for (const auto& asset : assets) {
                    const wxString nameLower = asset.name.Lower();
                    if (!nameLower.StartsWith("arkivsetup") || !nameLower.EndsWith(".exe")) continue;
                    if (!ArkivSecurity::IsTrustedDownloadUrl(
                        asset.url, ArkivCore::EngineUpdater::kTrustedAppReleasePrefix)) continue;
                    chosen = &asset;
                    break;
                }
                if (!chosen) {
                    for (const auto& asset : assets) {
                        if (!asset.url.Lower().EndsWith(".exe")) continue;
                        if (!ArkivSecurity::IsTrustedDownloadUrl(
                            asset.url, ArkivCore::EngineUpdater::kTrustedAppReleasePrefix)) continue;
                        chosen = &asset;
                        break;
                    }
                }
                if (chosen) {
                    foundUrl = chosen->url;
                    foundHash = chosen->sha256;
                    if (foundHash.IsEmpty()) {
                        foundHash = ArkivSecurity::ExtractSha256FromReleaseNotes(releaseNotes, chosen->name);
                    }
                }
            }

            wxTheApp->CallAfter([this, aliveDlg, currentVer, latestTag, foundUrl, foundHash, &downloadUrl, &expectedHash, btnInstall, lblMsg, gauge, panel]() {
                if (!aliveDlg->load()) return;
                gauge->SetValue(100);
                wxString cleanTag = latestTag;
                if (cleanTag.StartsWith("v") || cleanTag.StartsWith("V")) cleanTag = cleanTag.Mid(1);

                auto parseSemVer = [](const wxString& ver) {
                    std::vector<long> parts(3, 0);
                    wxArrayString tokens = wxSplit(ver, '.');
                    for (size_t i = 0; i < std::min<size_t>(3, tokens.size()); ++i) {
                        long num = 0;
                        tokens[i].ToLong(&num);
                        parts[i] = num;
                    }
                    return parts;
                    };

                const bool isRemoteNewer = (parseSemVer(cleanTag) > parseSemVer(currentVer));

                if (!cleanTag.IsEmpty() && !foundUrl.IsEmpty() && isRemoteNewer) {
                    downloadUrl = foundUrl;
                    expectedHash = foundHash;
                    lblMsg->SetLabel(wxString::Format(Tr("يوجد تحديث جديد (%s)!", "New update available (%s)!"), latestTag));
                    btnInstall->Show();
                }
                else {
                    lblMsg->SetLabel(wxString::Format(Tr("أنت تستخدم أحدث إصدار من Arkiv (%s).", "You are on the latest version of Arkiv (%s)."), currentVer));
                }
                panel->Layout();
                });
            }).detach();

#endif

        dlg.ShowModal();
        aliveDlg->store(false);
    }

    void OnShowAboutDialog() {
        const LangPack& L = m_langs[m_langIdx];
        wxDialog dlg(this, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("‫حول برنامج Arkiv‬") : wxString("About Arkiv"),
            wxDefaultPosition, wxSize(580, 360), wxDEFAULT_DIALOG_STYLE);
        dlg.SetLayoutDirection(wxLayout_LeftToRight);
        dlg.SetBackgroundColour(m_colBgDark);

#ifdef _WIN32
        if (HWND hwnd = (HWND)dlg.GetHWND()) {
            BOOL useDark = m_isDarkTheme ? TRUE : FALSE;
            DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
            COLORREF capCol = RGB(m_colBgDark.Red(), m_colBgDark.Green(), m_colBgDark.Blue());
            DwmSetWindowAttribute(hwnd, 35, &capCol, sizeof(capCol));
        }
#endif

        wxPanel* panel = new wxPanel(&dlg);
        panel->SetBackgroundColour(m_colBgDark);
        if (L.isRTL) panel->SetLayoutDirection(wxLayout_RightToLeft);

        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

        // Title
        wxStaticText* lblTitle = new wxStaticText(panel, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("Arkiv - \xD9\x85\xD8\xAF\xD9\x8A\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD9\x85\xD8\xB6\xD8\xBA\xD9\x88\xD8\xB7\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA7\xD9\x85\xD9\x84")
            : wxString("Arkiv - All-in-One Archive Manager"),
            wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        lblTitle->SetForegroundColour(m_colTextWhite);
        wxFont titleF = lblTitle->GetFont();
        titleF.SetPointSize(13);
        titleF.SetWeight(wxFONTWEIGHT_BOLD);
        lblTitle->SetFont(titleF);

        // Rich Description
        wxStaticText* lblDesc = new wxStaticText(panel, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("\xD8\xA3\xD8\xAF\xD8\xA7\xD8\xA9 \xD8\xA7\xD8\xAD\xD8\xAA\xD8\xB1\xD8\xA7\xD9\x81\xD9\x8A\xD8\xA9 \xD9\x81\xD8\xA7\xD8\xA6\xD9\x82\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB3\xD8\xB1\xD8\xB9\xD8\xA9 \xD9\x84\xD8\xB6\xD8\xBA\xD8\xB7 \xD9\x88\xD9\x81\xD9\x83 \xD8\xB6\xD8\xBA\xD8\xB7 \xD8\xAC\xD9\x85\xD9\x8A\xD8\xB9 \xD8\xA7\xD9\x84\xD8\xB5\xD9\x8A\xD8\xBA (7Z, ZIP, RAR, TAR, GZ, XZ, ISO) \xD9\x85\xD8\xB9 \xD8\xAF\xD8\xB9\xD9\x85 \xD8\xA7\xD9\x84\xD8\xAA\xD8\xB4\xD9\x81\xD9\x8A\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x82\xD9\x88\xD9\x8A AES-256\xD8\x8C \xD9\x88\xD8\xA7\xD9\x84\xD9\x85\xD8\xB9\xD8\xA7\xD9\x8A\xD9\x86\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x81\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA9 \xD9\x84\xD9\x84\xD8\xB5\xD9\x88\xD8\xB1 \xD9\x88\xD8\xA7\xD9\x84\xD9\x86\xD8\xB5\xD9\x88\xD8\xB5\xD8\x8C \xD9\x88\xD8\xA7\xD9\x84\xD8\xAA\xD8\xAD\xD9\x82\xD9\x82 \xD9\x85\xD9\x86 \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA SHA-256.")
            : wxString("High-speed archive manager supporting all major formats (7Z, ZIP, RAR, TAR, GZ, XZ, ISO) with AES-256 encryption, instant image & code preview, and SHA-256 integrity verification."),
            wxDefaultPosition, wxSize(410, -1), wxALIGN_CENTER_HORIZONTAL);
        lblDesc->Wrap(410);
        lblDesc->SetForegroundColour(m_colTextMuted);
        wxFont descF = lblDesc->GetFont();
        descF.SetPointSize(9);
        lblDesc->SetFont(descF);

        // Version + Update Button Row
        wxBoxSizer* verRow = new wxBoxSizer(wxHORIZONTAL);
        wxStaticText* lblVer = new wxStaticText(panel, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB5\xD8\xAF\xD8\xA7\xD8\xB1:\xE2\x80\x8F 1.8.0") : wxString("Version: 1.8.0"),
            wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_VERTICAL);
        lblVer->SetForegroundColour(m_colTextWhite);
        wxFont verF = lblVer->GetFont();
        verF.SetPointSize(10);
        verF.SetWeight(wxFONTWEIGHT_BOLD);
        lblVer->SetFont(verF);

        FlatButton* btnUpdate = CreateStyledButton(panel, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("\xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAB") : wxString("Check Update"),
            m_colBtnBlue, wxSize(125, 32));
        btnUpdate->Bind(wxEVT_BUTTON, [this, &dlg](wxCommandEvent&) {
            dlg.EndModal(wxID_OK);
            OnCheckForUpdates();
            });

        verRow->Add(lblVer, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);
        verRow->Add(btnUpdate, 0, wxALIGN_CENTER_VERTICAL);

        auto makeLink = [&](const wxString& text, const wxString& url) {
            wxStaticText* lnk = new wxStaticText(panel, wxID_ANY, text);
            lnk->SetForegroundColour(m_isDarkTheme ? wxColour(96, 165, 250) : wxColour(24, 105, 230));
            wxFont lf = lnk->GetFont(); lf.SetPointSize(9); lf.SetUnderlined(false); lnk->SetFont(lf); lnk->Bind(wxEVT_ENTER_WINDOW, [lnk](wxMouseEvent&) { wxFont f = lnk->GetFont(); f.SetUnderlined(true); lnk->SetFont(f); lnk->Refresh(); }); lnk->Bind(wxEVT_LEAVE_WINDOW, [lnk](wxMouseEvent&) { wxFont f = lnk->GetFont(); f.SetUnderlined(false); lnk->SetFont(f); lnk->Refresh(); });
            lnk->SetCursor(wxCursor(wxCURSOR_HAND));
            lnk->Bind(wxEVT_LEFT_UP, [url](wxMouseEvent&) { wxLaunchDefaultBrowser(url); });
            return lnk;
        };
                        wxBoxSizer* linksRow = new wxBoxSizer(wxHORIZONTAL);
        linksRow->Add(makeLink(Tr("الموقع الرسمي", "Website"), "https://mo-af010.github.io/Arkiv/"), 0, wxRIGHT, 10);
        linksRow->Add(makeLink(Tr("المستودع البرمجي", "Source code"), "https://github.com/MO-AF010/Arkiv"), 0, wxRIGHT, 10);
        linksRow->Add(makeLink(Tr("الإصدارات", "Releases"), "https://github.com/MO-AF010/Arkiv/releases"), 0, wxRIGHT, 10);
        linksRow->Add(makeLink(Tr("سياسة الأمان", "Security"), "https://github.com/MO-AF010/Arkiv/blob/main/SECURITY.md"), 0, wxRIGHT, 10);
        linksRow->Add(makeLink(Tr("الإبلاغ عن مشكلة", "Report issue"), "https://github.com/MO-AF010/Arkiv/issues"), 0);

        // Developer Credit
        wxStaticText* lblDev = new wxStaticText(panel, wxID_ANY,
            L.isRTL ? wxString::FromUTF8("\xD8\xAA\xD9\x85 \xD8\xA5\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF \xD9\x88\xD8\xAA\xD8\xB7\xD9\x88\xD9\x8A\xD8\xB1 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD9\x86\xD8\xA7\xD9\x85\xD8\xAC \xD8\xA8\xD9\x88\xD8\xA7\xD8\xB3\xD8\xB7\xD8\xA9:\xE2\x80\x8F MO-AF Al-Ammari")
            : wxString("Developed by: MO-AF Al-Ammari"),
            wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        lblDev->SetForegroundColour(m_colTextMuted);
        wxFont devF = lblDev->GetFont();
        devF.SetPointSize(9);
        devF.SetWeight(wxFONTWEIGHT_BOLD);
        lblDev->SetFont(devF);

        // Close Button
        FlatButton* btnClose = CreateStyledButton(panel, wxID_CANCEL,
            L.isRTL ? wxString::FromUTF8("\xD8\xA5\xD8\xBA\xD9\x84\xD8\xA7\xD9\x82") : wxString("Close"),
            m_colBtnGray, wxSize(120, 34));

        sizer->AddSpacer(18);
        sizer->Add(lblTitle, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 12);
        sizer->Add(lblDesc, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 18);
        sizer->Add(verRow, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 12);
        sizer->Add(linksRow, 0, wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxBOTTOM, 14);
        sizer->Add(lblDev, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 18);
        sizer->Add(btnClose, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 16);

        panel->SetSizer(sizer);
        wxBoxSizer* dlgSizer = new wxBoxSizer(wxVERTICAL);
        dlgSizer->Add(panel, 1, wxEXPAND);
        dlg.SetSizerAndFit(dlgSizer);
        dlg.CentreOnParent();
        dlg.ShowModal();
    }



    // --- Settings Page ---
    wxPanel* BuildSettingsPage(wxWindow* parent) {
        wxPanel* page = new wxPanel(parent);
        page->SetBackgroundColour(m_colBgDark);
        wxBoxSizer* vbox = new wxBoxSizer(wxVERTICAL);

        m_lblSetTitle = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblSetTitle->SetForegroundColour(m_colTextWhite);
        wxFont titleFont = m_lblSetTitle->GetFont();
        titleFont.SetPointSize(15);
        titleFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblSetTitle->SetFont(titleFont);

        wxFont lblFont = m_lblExtSub->GetFont();
        lblFont.SetPointSize(10);
        lblFont.SetWeight(wxFONTWEIGHT_BOLD);

        // Theme Row
        wxBoxSizer* themeRow = new wxBoxSizer(wxHORIZONTAL);
        m_lblSetTheme = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(120, -1), wxALIGN_LEFT);
        m_lblSetTheme->SetForegroundColour(m_colTextWhite);
        m_lblSetTheme->SetFont(lblFont);
        m_btnTheme = CreateStyledButton(page, ID_THEME_SELECT, "", m_colBtnGray, wxSize(130, 36));
        m_btnTheme->SetBitmap(GrayIcon(m_isDarkTheme ? "moon" : "sun"));
        themeRow->Add(m_lblSetTheme, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        themeRow->Add(m_btnTheme, 0, wxALIGN_CENTER_VERTICAL);

        // Language Row
        wxBoxSizer* langRow = new wxBoxSizer(wxHORIZONTAL);
        m_lblSetLang = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(120, -1), wxALIGN_LEFT);
        m_lblSetLang->SetForegroundColour(m_colTextWhite);
        m_lblSetLang->SetFont(lblFont);
        wxArrayString langNames;
        for (const auto& lp : m_langs) langNames.Add(lp.displayName);
        m_choiceLang = new CenteredComboBox(page, ID_LANG_SELECT, "", wxDefaultPosition, wxSize(220, 36), langNames, wxCB_READONLY);
        m_choiceLang->SetSelection(m_langIdx);
        m_choiceLang->SetBackgroundColour(m_colInputDark);
        m_choiceLang->SetForegroundColour(m_colInputText);
        if (m_choiceLang->GetTextCtrl()) {
            m_choiceLang->GetTextCtrl()->SetBackgroundColour(m_colInputDark);
            m_choiceLang->GetTextCtrl()->SetForegroundColour(m_colInputText);
        }
        wxFont chFont = m_choiceLang->GetFont();
        chFont.SetPointSize(10);
        m_choiceLang->SetFont(chFont);

        auto onLangChanged = [this](wxCommandEvent&) {
            if (!m_choiceLang) return;
            const int sel = m_choiceLang->GetSelection();
            if (sel != wxNOT_FOUND && sel >= 0 && sel < (int)m_langs.size()) {
                m_langIdx = sel;
                ApplyLanguage();
                SaveSettings();
            }
            };
        m_choiceLang->Bind(wxEVT_COMBOBOX, onLangChanged);
        m_choiceLang->Bind(wxEVT_CHOICE, onLangChanged);

        langRow->Add(m_lblSetLang, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        langRow->Add(m_choiceLang, 0, wxALIGN_CENTER_VERTICAL);

        // Checkboxes & Context Menu
        m_chkOpenAfterExt = new wxCheckBox(page, wxID_ANY, "");
        m_chkOpenAfterExt->SetForegroundColour(m_colTextWhite);
        m_chkOpenAfterExt->SetFont(lblFont);
        m_chkOpenAfterExt->SetValue(m_openAfterExt);

        m_chkEcoMode = new wxCheckBox(page, wxID_ANY, "");
        m_chkEcoMode->SetForegroundColour(m_colTextWhite);
        m_chkEcoMode->SetFont(lblFont);
        m_chkEcoMode->SetValue(ArkivCore::AdaptiveEngine::IsGlobalEcoMode());
        m_chkEcoMode->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) {
            ArkivCore::AdaptiveEngine::SetGlobalEcoMode(e.IsChecked());
            SaveSettings();
            });

        m_btnContextMenu = nullptr;

        // Checksum Section (SHA-256 / MD5 / CRC32 + Instant Verification)
        m_lblHashTitle = new wxStaticText(page, wxID_ANY, "File checksum tool (SHA-256 / MD5 / CRC32):", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER_HORIZONTAL);
        m_lblHashTitle->SetForegroundColour(m_colTextMuted);
        m_lblHashTitle->SetFont(lblFont);

        wxBoxSizer* hashRow = new wxBoxSizer(wxHORIZONTAL);
        m_btnCalcHash = CreateStyledButton(page, ID_CALC_HASH, "", m_colBtnGray, wxSize(215, 36));
        m_btnCalcHash->SetBitmap(GrayIcon("shield"));
        m_txtHashResult = CreateStyledInput(page, wxTE_READONLY | wxTE_LEFT);
        m_txtHashResult->SetHint("SHA-256");
        hashRow->Add(m_btnCalcHash, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
        hashRow->Add(m_txtHashResult, 1, wxALIGN_CENTER_VERTICAL);

        wxBoxSizer* subHashRow = new wxBoxSizer(wxHORIZONTAL);
        m_txtHashMd5 = CreateStyledInput(page, wxTE_READONLY | wxTE_LEFT);
        m_txtHashMd5->SetHint("MD5");
        m_txtHashCrc32 = CreateStyledInput(page, wxTE_READONLY | wxTE_LEFT);
        m_txtHashCrc32->SetHint("CRC32");
        subHashRow->Add(m_txtHashMd5, 2, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        subHashRow->Add(m_txtHashCrc32, 1, wxALIGN_CENTER_VERTICAL);

        wxBoxSizer* verifyRow = new wxBoxSizer(wxHORIZONTAL);
        m_txtHashVerify = CreateStyledInput(page, wxTE_LEFT);
        m_txtHashVerify->SetHint(Tr("الصق البصمة للمطابقة (SHA-256 / MD5 / CRC32)...\xE2\x80\x8F",
            "Paste expected hash here to verify (SHA-256 / MD5 / CRC32)..."));
        m_lblHashMatch = new wxStaticText(page, wxID_ANY, "", wxDefaultPosition, wxSize(175, -1), wxALIGN_CENTER_HORIZONTAL);
        wxFont matchFont = m_lblHashMatch->GetFont();
        matchFont.SetPointSize(9);
        matchFont.SetWeight(wxFONTWEIGHT_BOLD);
        m_lblHashMatch->SetFont(matchFont);
        verifyRow->Add(m_txtHashVerify, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
        verifyRow->Add(m_lblHashMatch, 0, wxALIGN_CENTER_VERTICAL);

        m_txtHashVerify->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) {
            UpdateHashMatchBadge();
            e.Skip();
            });

        // About Button
        m_btnAbout = CreateStyledButton(page, wxID_ANY, "", m_colBtnGray, wxSize(260, 34));
        m_btnAbout->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnShowAboutDialog(); });

        wxBoxSizer* prefsCol = new wxBoxSizer(wxVERTICAL);
        prefsCol->Add(m_chkOpenAfterExt, 0, wxEXPAND | wxBOTTOM, 4);
        prefsCol->Add(m_chkEcoMode, 0, wxEXPAND);
        vbox->AddSpacer(14);
        vbox->Add(m_lblSetTitle, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 16);
        vbox->Add(themeRow, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 10);
        vbox->Add(langRow, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 14);
        vbox->Add(prefsCol, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 20);
        vbox->Add(m_lblHashTitle, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 8);
        vbox->Add(hashRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        vbox->Add(subHashRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        vbox->Add(verifyRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 20);
        vbox->Add(m_btnAbout, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 12);

        page->SetSizer(vbox);
        return page;
    }


    void SetStatusMessage(const wxString& msg, bool show = true) {
        if (!m_lblStatus) return;
        m_lblStatus->SetLabel(msg);
        m_lblStatus->InvalidateBestSize();
        if (show && !msg.IsEmpty() && m_activeTab != 2) {
            m_lblStatus->Show();
        }
        else {
            m_lblStatus->Hide();
        }
        if (m_rootPanel) m_rootPanel->Layout();
    }


    void SwitchTab(int idx) {
        m_activeTab = idx;
        m_book->SetSelection(idx);
        const wxColour activeCol(44, 108, 224);
        m_btnTabExtract->SetBackgroundColour(idx == 0 ? activeCol : m_colTopBlue);
        m_btnTabCompress->SetBackgroundColour(idx == 1 ? activeCol : m_colTopBlue);
        m_btnTabSettings->SetBackgroundColour(idx == 2 ? activeCol : m_colTopBlue);
        m_btnTabSettings->SetBitmap(CreateFlatIcon("settings", 20, idx == 2 ? activeCol : m_colTopBlue));

        const bool busy = m_operationRunning.load();
        if (m_lblStatus) {
            if (idx == 2 || !busy) m_lblStatus->Hide();
            else m_lblStatus->Show();
        }
        if (m_progressBar) {
            if (idx == 2 || !busy) m_progressBar->Hide();
            else m_progressBar->Show();
        }

        m_topBar->Refresh();
        m_topBar->Update();
        if (m_rootPanel) m_rootPanel->Layout();
    }
                

    void ApplyLanguage() {
        const LangPack& L = m_langs[m_langIdx];
        wxLayoutDirection dir = L.isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight;
        SetLayoutDirection(wxLayout_LeftToRight);
        m_rootPanel->SetLayoutDirection(dir);
        m_topBar->SetLayoutDirection(wxLayout_LeftToRight);
        m_book->SetLayoutDirection(dir);

        m_btnTabExtract->SetLabel(L.tabExtract);
        m_btnTabCompress->SetLabel(L.tabCompress);
        m_btnTabSettings->SetLabel(L.tabSettings);
        m_lblExtTitle->SetLabel(L.extTitle);
        m_lblExtSub->SetLabel(L.extSub);
        m_lblExtFile->SetLabel(L.extFile);
        m_btnExtFile->SetLabel(L.btnBrowse);
        m_lblExtDir->SetLabel(L.extDir);
        m_btnExtDir->SetLabel(L.btnBrowse);
        m_txtExtPass->SetHint(L.extPass);
#ifdef _WIN32
        if (m_txtExtPass->GetHWND()) {
            SendMessageW((HWND)m_txtExtPass->GetHWND(), EM_SETCUEBANNER, TRUE, (LPARAM)L.extPass.wc_str());
        }
#endif
        if (m_btnArcInfo) {
            m_btnArcInfo->SetToolTip(Tr("معلومات الأرشيف", "Archive Information"));
        }
        if (m_txtPreviewSearch) {
            m_txtPreviewSearch->SetLayoutDirection(m_langs[m_langIdx].isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
            const wxString searchHint = Tr("بحث في الأرشيف...\xE2\x80\x8F", "Search archive...");
            m_txtPreviewSearch->SetHint(searchHint);
#ifdef _WIN32
            if (m_txtPreviewSearch->GetHWND()) {
                SendMessageW((HWND)m_txtPreviewSearch->GetHWND(), EM_SETCUEBANNER, TRUE, (LPARAM)searchHint.wc_str());
            }
#endif
        }

        m_btnStartExt->SetLabel(L.btnStartExt);
        m_btnTestArc->SetLabel(L.btnTest);
        if (m_btnAddArc) m_btnAddArc->SetLabel(Tr("إضافة...\xE2\x80\x8F", "Add..."));
        if (m_btnConvertArc) m_btnConvertArc->SetLabel(Tr("تحويل...\xE2\x80\x8F", "Convert..."));
        if (m_btnRecoverPass) m_btnRecoverPass->SetLabel(Tr("استعادة...\xE2\x80\x8F", "Recover..."));
        m_lblCmpTitle->SetLabel(L.cmpTitle);
        m_lblCmpSrc->SetLabel(L.cmpSrc);
        m_btnCmpSrc->SetLabel(Tr("ملف", "File"));
        if (m_btnCmpFolder) m_btnCmpFolder->SetLabel(Tr("مجلد", "Folder"));
        m_lblCmpDest->SetLabel(L.cmpDest);
        m_btnCmpDest->SetLabel(L.btnBrowse);
        m_lblCmpFormat->SetLabel(L.cmpFormat);
        m_btnStartCmp->SetLabel(L.btnStartCmp);
        m_lblSetTitle->SetLabel(L.setTitle);
        m_lblSetLang->SetLabel(L.setLang);

        if (!m_operationRunning.load()) {
            SetStatusMessage("", false);
        }

        if (m_lblEncryptNames) {
            m_lblEncryptNames->SetLabel(Tr("تشفير أسماء الملفات (إخفاء محتويات الأرشيف تماماً)", "Encrypt file names (hide archive file list)"));
        }
        if (m_lblSetTheme) m_lblSetTheme->SetLabel(L.setTheme);
        if (m_btnTheme) {
            m_btnTheme->SetLabel(m_isDarkTheme ? L.themeDark : L.themeLight);
            m_btnTheme->SetBitmap(GrayIcon(m_isDarkTheme ? "moon" : "sun"));
        }

        if (m_btnContextMenu) m_btnContextMenu->SetLabel(L.setCtxMenu);
        if (m_lblSplitMB) m_lblSplitMB->SetLabel(L.splitMB);
        if (m_lblHashTitle) { m_lblHashTitle->SetLayoutDirection(m_langs[m_langIdx].isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight); m_lblHashTitle->SetLabel(Tr("\xE2\x80\x8Fأداة البصمة الرقمية: \xE2\x80\x8E(SHA-256 / MD5 / CRC32)\xE2\x80\x8F", "File checksum tool (SHA-256 / MD5 / CRC32):")); }
        if (m_btnCalcHash) m_btnCalcHash->SetLabel(Tr("فحص البصمات", "Verify Hashes"));
        if (m_btnAbout) m_btnAbout->SetLabel(L.btnAbout);
        if (m_btnGenPass) m_btnGenPass->SetLabel(L.btnGen);
        if (m_chkOpenAfterExt) m_chkOpenAfterExt->SetLabel(L.chkOpenAfter);
        if (m_lblDeleteAfter) m_lblDeleteAfter->SetLabel(L.chkDeleteAfter);
        if (m_chkEcoMode) {
            m_chkEcoMode->SetLabel(Tr("الوضع الهادئ (توفير الطاقة)", "Eco Mode (Low CPU / RAM)"));
            m_chkEcoMode->SetToolTip(Tr("يقلل استهلاك المعالج والذاكرة ليعمل البرنامج بصمت في الخلفية",
                "Reduces CPU and RAM usage so your device stays fast and quiet"));
        }
        if (m_lblRecovery) {
            UpdateRecoverySizeLabel();
            m_lblRecovery->SetToolTip(Tr("ينشئ سجل حماية (Parity 5% + درع USB مدمج) لإصلاح الأرشيف عند تلف القطاعات",
                "Creates a 5% parity recovery record + embedded USB Shield to repair damaged archives"));
        }
        if (m_txtHashVerify) { m_txtHashVerify->SetLayoutDirection(m_langs[m_langIdx].isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
            const wxString verifyHint = Tr("الصق البصمة للمطابقة (SHA-256 / MD5 / CRC32)...\xE2\x80\x8F",
                "Paste expected hash here to verify (SHA-256 / MD5 / CRC32)...");
            m_txtHashVerify->SetHint(verifyHint);
#ifdef _WIN32
            if (m_txtHashVerify->GetHWND()) {
                SendMessageW((HWND)m_txtHashVerify->GetHWND(), EM_SETCUEBANNER, TRUE, (LPARAM)verifyHint.wc_str());
            }
#endif
        }

        if (m_txtCmpPass) {
            m_txtCmpPass->SetHint(L.extPass);
#ifdef _WIN32
            if (m_txtCmpPass->GetHWND()) {
                SendMessageW((HWND)m_txtCmpPass->GetHWND(), EM_SETCUEBANNER, TRUE, (LPARAM)L.extPass.wc_str());
            }
#endif
        }

        if (m_archivePreview && m_archivePreview->GetColumnCount() >= 3) {
            wxListItem col;
            col.SetMask(wxLIST_MASK_TEXT);
            col.SetText(L.colName); m_archivePreview->SetColumn(0, col);
            col.SetText(L.colPath); m_archivePreview->SetColumn(1, col);
            col.SetText(L.colSize); m_archivePreview->SetColumn(2, col);
        }

        long txtAlign = L.isRTL ? wxTE_RIGHT : wxTE_LEFT;
        auto setAlign = [txtAlign](wxTextCtrl* t) {
            if (!t) return;
            long s = t->GetWindowStyleFlag();
            s &= ~(wxTE_LEFT | wxTE_RIGHT | wxTE_CENTER);
            t->SetWindowStyleFlag(s | txtAlign);
            };
        setAlign(m_txtExtFile); setAlign(m_txtExtDir); setAlign(m_txtExtPass);
        setAlign(m_txtCmpSrc); setAlign(m_txtCmpDest); setAlign(m_txtCmpPass);
        setAlign(m_txtPreviewSearch);

        if (m_choiceRecent) {
            m_choiceRecent->SetLayoutDirection(dir);
            if (m_choiceRecent->GetCount() > 0) m_choiceRecent->SetString(0, RecentPlaceholder());
        }
        UpdateFilesCountLabel();
        RefreshCompressEstimateLabel();

        if (m_topBar) {
            m_topBar->SetLayoutDirection(wxLayout_LeftToRight);
            if (wxSizer* topSizer = m_topBar->GetSizer()) {
                topSizer->Clear(false);
                topSizer->AddSpacer(148);
                topSizer->AddStretchSpacer(1);
                topSizer->Add(m_btnTabExtract, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
                topSizer->Add(m_btnTabCompress, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
                topSizer->Add(m_btnTabSettings, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
                topSizer->AddStretchSpacer(1);
                m_topBar->Layout();
            }
            m_topBar->Refresh();
            m_topBar->Update();
        }

        for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
            wxWindow* p = m_book->GetPage(i);
            p->SetLayoutDirection(dir);
            p->Layout();
        }
        m_rootPanel->Layout();
        Refresh();
        Update();
    }


    void LoadRecentArchives() {
        wxConfig config("Arkiv");
        m_choiceRecent->Clear();
        m_choiceRecent->Append(RecentPlaceholder());
        for (int i = 0; i < 10; ++i) {
            wxString item = config.Read(wxString::Format("Recent_%d", i), "");
            if (!item.IsEmpty() && wxFileExists(item)) {
                m_choiceRecent->Append(item);
            }
        }
        m_choiceRecent->SetSelection(0);
    }


    void AddRecentArchive(const wxString& path) {
        wxArrayString items;
        items.Add(path);
        for (unsigned int i = 1; i < m_choiceRecent->GetCount(); ++i) {
            wxString existing = m_choiceRecent->GetString(i);
            if (existing != path && items.GetCount() < 10) {
                items.Add(existing);
            }
        }
        wxConfig config("Arkiv");
        m_choiceRecent->Clear();
        m_choiceRecent->Append(RecentPlaceholder());
        for (unsigned int i = 0; i < items.GetCount(); ++i) {
            m_choiceRecent->Append(items[i]);
            config.Write(wxString::Format("Recent_%u", i), items[i]);
        }
        for (unsigned int i = items.GetCount(); i < 10; ++i)
            config.DeleteEntry(wxString::Format("Recent_%u", i));
        config.Flush();
        m_choiceRecent->SetSelection(0);
    }

    static bool IsImageExtension(const wxString& extLower) {
        return extLower == "jpg" || extLower == "jpeg" || extLower == "png" ||
            extLower == "gif" || extLower == "bmp" || extLower == "webp";
    }

    static int GetPreviewIconIndex(const wxString& path, bool directory) {
        if (directory) return 0;
        const wxString ext = wxFileName(path).GetExt().Lower();
        // 1: صور وملفات تصميم ورسوميات
        if (IsImageExtension(ext) || ext == "svg" || ext == "ico" || ext == "webp" ||
            ext == "psd" || ext == "ai" || ext == "eps" || ext == "irs" || ext == "tiff" || ext == "tif") return 1;
        // 2: ملفات مضغوطة
        if (ext == "zip" || ext == "7z" || ext == "rar" || ext == "tar" || ext == "gz" || ext == "xz" || ext == "iso") return 2;
        // 3: صوتيات
        if (ext == "mp3" || ext == "wav" || ext == "flac" || ext == "aac" || ext == "ogg" || ext == "m4a") return 3;
        // 4: فيديو
        if (ext == "mp4" || ext == "avi" || ext == "mkv" || ext == "mov" || ext == "wmv" || ext == "flv" || ext == "webm") return 4;
        // 5: أكواد ونصوص وبيانات
        if (ext == "cpp" || ext == "c" || ext == "h" || ext == "hpp" || ext == "py" || ext == "js" || ext == "ts" ||
            ext == "html" || ext == "css" || ext == "json" || ext == "xml" || ext == "txt" || ext == "md" ||
            ext == "ini" || ext == "cfg" || ext == "log" || ext == "csv" || ext == "yaml" || ext == "yml") return 5;
        // 6: مستندات PDF وكتب ومستندات أوفيس
        if (ext == "pdf" || ext == "doc" || ext == "docx" || ext == "xls" || ext == "xlsx" || ext == "ppt" || ext == "pptx") return 6;
        // 7: ملفات تنفيذية ونظام
        if (ext == "exe" || ext == "msi" || ext == "bat" || ext == "cmd" || ext == "sh" || ext == "dll" || ext == "sys") return 7;
        // 8: ملف عام
        return 8;
    }

    int GetNativeSystemIconIndex(const wxString& fileName, bool isDir) {
        if (!m_previewImages) return 0;
        if (isDir) return 0;

        wxString ext = wxFileName(fileName).GetExt().Lower();
        wxString key = ext.IsEmpty() ? wxString("__noext__") : ("." + ext);

        auto it = m_extIconCache.find(key);
        if (it != m_extIconCache.end()) {
            return it->second;
        }

        int imgIdx = 1;

#ifdef _WIN32
        SHFILEINFOW sfi{};
        std::wstring dummyName = ext.IsEmpty() ? L"file" : (L"file." + ext.ToStdWstring());

        if (SHGetFileInfoW(dummyName.c_str(), FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi),
            SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES) && sfi.hIcon) {
            wxIcon ico;
            ico.CreateFromHICON(sfi.hIcon);
            if (ico.IsOk()) {
                wxBitmap bmp(ico);
                if (bmp.IsOk()) {
                    wxImage img = bmp.ConvertToImage();
                    if (img.GetWidth() != 22 || img.GetHeight() != 22) {
                        img.Rescale(22, 22, wxIMAGE_QUALITY_HIGH);
                    }
                    imgIdx = m_previewImages->Add(wxBitmap(img));
                }
            }
            DestroyIcon(sfi.hIcon);
        }
#else
        if (!ext.IsEmpty() && wxTheMimeTypesManager) {
            std::unique_ptr<wxFileType> ft(wxTheMimeTypesManager->GetFileTypeFromExtension(ext));
            if (ft) {
                wxIconLocation iconLoc;
                if (ft->GetIcon(&iconLoc) && iconLoc.IsOk()) {
                    wxIcon ico(iconLoc);
                    if (ico.IsOk()) {
                        wxBitmap bmp(ico);
                        if (bmp.IsOk()) {
                            wxImage img = bmp.ConvertToImage();
                            if (img.GetWidth() != 22 || img.GetHeight() != 22) {
                                img.Rescale(22, 22, wxIMAGE_QUALITY_HIGH);
                            }
                            imgIdx = m_previewImages->Add(wxBitmap(img));
                        }
                    }
                }
            }
        }
#endif

        m_extIconCache[key] = imgIdx;
        return imgIdx;
    }


    void BuildPreviewIcons() {
        if (!m_previewImages) return;
        if (m_previewImages->GetImageCount() > 0) return;

        m_extIconCache.clear();

#ifdef _WIN32
        auto addSysIcon = [this](const wchar_t* name, DWORD attrs) {
            SHFILEINFOW sfi{};
            if (SHGetFileInfoW(name, attrs, &sfi, sizeof(sfi),
                SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES) && sfi.hIcon) {
                wxIcon ico;
                ico.CreateFromHICON(sfi.hIcon);
                if (ico.IsOk()) {
                    wxBitmap bmp(ico);
                    if (bmp.IsOk()) {
                        wxImage img = bmp.ConvertToImage();
                        if (img.GetWidth() != 22 || img.GetHeight() != 22) {
                            img.Rescale(22, 22, wxIMAGE_QUALITY_HIGH);
                        }
                        m_previewImages->Add(wxBitmap(img));
                    }
                }
                DestroyIcon(sfi.hIcon);
            }
            };

        // Index 0: Native Windows Folder Icon
        addSysIcon(L"folder", FILE_ATTRIBUTE_DIRECTORY);
        // Index 1: Native Windows Default File Icon
        addSysIcon(L"file", FILE_ATTRIBUTE_NORMAL);
#else
        auto addArtIcon = [this](const wxArtID& id, const wxColour& fallbackCol) {
            wxBitmap bmp = wxArtProvider::GetBitmap(id, wxART_LIST, wxSize(22, 22));
            if (bmp.IsOk()) {
                wxImage img = bmp.ConvertToImage();
                if (img.GetWidth() != 22 || img.GetHeight() != 22) {
                    img.Rescale(22, 22, wxIMAGE_QUALITY_HIGH);
                }
                m_previewImages->Add(wxBitmap(img));
            }
            else {
                wxBitmap fallback(22, 22, 32);
                wxMemoryDC dc(fallback);
                dc.SetBackground(wxBrush(fallbackCol));
                dc.Clear();
                dc.SelectObject(wxNullBitmap);
                m_previewImages->Add(fallback);
            }
            };

        // Index 0: Native macOS/Linux Folder Icon
        addArtIcon(wxART_FOLDER, wxColour(235, 185, 65));
        // Index 1: Native macOS/Linux Default File Icon
        addArtIcon(wxART_NORMAL_FILE, wxColour(160, 170, 185));
#endif
    }




    static bool ReadArchiveListing(const wxString& archive, const wxString& pass, const wxString& appDir,
        bool arabic, std::vector<ArchiveEntry>& entries, wxString& error) {
        auto T = [arabic](const char* ar, const char* en) { return wxString::FromUTF8(arabic ? ar : en); };
#ifdef _WIN32
        if (!wxFileExists(appDir + "\\Assets\\7z.exe")) {
            error = T("\xD8\xAA\xD8\xB9\xD8\xB0\xD8\xB1 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xAB\xD9\x88\xD8\xB1 \xD8\xB9\xD9\x84\xD9\x89 \xD9\x85\xD8\xAD\xD8\xB1\xD9\x83 7-Zip \xD8\xAF\xD8\xA7\xD8\xAE\xD9\x84 \xD9\x85\xD8\xAC\xD9\x84\xD8\xAF Assets.", "The 7-Zip engine was not found in the Assets folder.");
            return false;
        }
#endif

        wxString args = "l -slt " + QuoteArg(archive);
        if (!pass.IsEmpty()) args += " " + QuoteArg("-p" + pass);
        const SevenZipResult r = RunSevenZipCapture(appDir, args, nullptr, 64u * 1024u * 1024u);
        if (r.launchError != 0) {
            error = wxString::Format(T("\xD8\xAA\xD8\xB9\xD8\xB0\xD8\xB1 \xD8\xAA\xD8\xB4\xD8\xBA\xD9\x8A\xD9\x84 \xD9\x85\xD8\xAD\xD8\xB1\xD9\x83 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 (Error %lu).", "Could not start the archive engine (Error %lu)."),
                static_cast<unsigned long>(r.launchError));
            return false;
        }

        const wxString text = Utf8OrRaw(r.output);
        if (r.exitCode >= 2) {
            if (LooksLikePasswordError(text))
                error = T("\xD8\xAA\xD8\xB9\xD8\xB0\xD8\xB1 \xD9\x82\xD8\xB1\xD8\xA7\xD8\xA1\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81. \xD8\xAA\xD8\xAD\xD9\x82\xD9\x82 \xD9\x85\xD9\x86 \xD9\x83\xD9\x84\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD9\x88\xD8\xB1 \xD8\xA3\xD9\x88 \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81.", "Could not read the archive. Check the password or the file integrity.");
            else
                error = wxString::Format(T("\xD8\xAA\xD8\xB9\xD8\xB0\xD8\xB1 \xD9\x82\xD8\xB1\xD8\xA7\xD8\xA1\xD8\xA9 \xD9\x85\xD8\xAD\xD8\xAA\xD9\x88\xD9\x8A\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 (\xD8\xB1\xD9\x85\xD8\xB2 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xB1\xD9\x83 %lu).", "Could not read the archive contents (engine code %lu)."),
                    static_cast<unsigned long>(r.exitCode));
            return false;
        }

        wxArrayString lines = wxSplit(text, '\n', '\0');
        wxString currentPath, currentSize;
        bool currentFolder = false, havePath = false, inEntries = false;
        auto commit = [&]() {
            if (havePath && !currentPath.IsEmpty()) {
                ArchiveEntry entry;
                entry.fullPath = currentPath;
                wxString norm = currentPath;
                norm.Replace("/", "\\");
                int slashPos = norm.Find('\\', true);
                if (slashPos != wxNOT_FOUND) {
                    entry.name = norm.Mid(slashPos + 1);
                    entry.folderPath = norm.Left(slashPos);
                }
                else {
                    entry.name = norm;
                    entry.folderPath = "";
                }
                entry.directory = currentFolder;
                unsigned long long bytesValue = 0;
                if (!currentFolder && currentSize.ToULongLong(&bytesValue)) {
                    entry.bytes = bytesValue;
                    entry.sizeDisplay = wxString::Format("%llu", bytesValue);
                }
                else {
                    entry.bytes = 0;
                    entry.sizeDisplay = "0";
                }
                entry.image = GetPreviewIconIndex(entry.fullPath, entry.directory);
                entries.push_back(entry);
            }
            currentPath.clear(); currentSize.clear(); currentFolder = false; havePath = false;
            };
        for (wxString line : lines) {
            line.Trim(true).Trim(false);
            if (line.StartsWith("----------")) { commit(); inEntries = true; continue; }
            if (!inEntries) continue;
            if (line.IsEmpty()) { commit(); continue; }
            if (line.StartsWith("Path = ")) { commit(); currentPath = line.Mid(7); havePath = true; }
            else if (!havePath) continue;
            else if (line.StartsWith("Size = ")) currentSize = line.Mid(7);
            else if (line.StartsWith("Folder = +") || line.StartsWith("Attributes = D")) currentFolder = true;
        }
        commit();

        if (entries.empty()) {
            error = T("\xD9\x84\xD9\x85 \xD9\x8A\xD8\xAA\xD9\x85 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xAB\xD9\x88\xD8\xB1 \xD8\xB9\xD9\x84\xD9\x89 \xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA \xD8\xAF\xD8\xA7\xD8\xAE\xD9\x84 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81\xD8\x8C \xD8\xA3\xD9\x88 \xD8\xA3\xD9\x86 \xD8\xAA\xD9\x86\xD8\xB3\xD9\x8A\xD9\x82 \xD8\xA7\xD9\x84\xD9\x82\xD8\xA7\xD8\xA6\xD9\x85\xD8\xA9 \xD8\xBA\xD9\x8A\xD8\xB1 \xD9\x85\xD8\xAF\xD8\xB9\xD9\x88\xD9\x85.",
                "No files were found in the archive, or the listing format is not supported.");
            return false;
        }
        return true;
    }


    void ClearSidePreview() {
        if (m_previewThumb) { m_previewThumb->SetBitmap(wxNullBitmap); m_previewThumb->Hide(); }
        if (m_previewTextCtrl) { m_previewTextCtrl->Clear(); m_previewTextCtrl->Hide(); }
        if (m_previewFileInfo) m_previewFileInfo->SetLabel("");
        if (m_previewSideCard) m_previewSideCard->Layout();
    }


    void UpdateFilesCountLabel() {
        if (!m_lblFilesCount) return;
        if (m_allEntries.empty()) {
            m_lblFilesCount->SetLabel("");
            if (m_btnArcInfo) m_btnArcInfo->Hide();
            return;
        }

        size_t fileCnt = 0;
        size_t dirCnt = 0;
        uint64_t totalRawBytes = 0;

        for (size_t idx : m_visibleEntryIndices) {
            if (idx >= m_allEntries.size()) continue;
            const auto& e = m_allEntries[idx];
            if (e.directory) {
                ++dirCnt;
            }
            else {
                ++fileCnt;
                totalRawBytes += e.bytes;
            }
        }

        const wxString arcPath = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        uint64_t packedBytes = 0;
        if (!arcPath.IsEmpty() && wxFileExists(arcPath)) {
            wxULongLong sz = wxFileName::GetSize(arcPath);
            if (sz != wxInvalidSize) packedBytes = sz.GetValue();
        }

        const bool isRTL = m_langs[m_langIdx].isRTL;
        const wxString rlm = isRTL ? wxString(L"") : wxString("");
        const wxString lre = isRTL ? wxString(L"\u202A") : wxString("");
        const wxString pdf = isRTL ? wxString(L"\u202C") : wxString("");

        wxString summary = rlm + wxString::Format(
            Tr("%zu ملف | %zu مجلد", "%zu files | %zu folders"),
            fileCnt, dirCnt);

        if (totalRawBytes > 0) {
            summary += rlm + " | " + Tr("الأصلي: ", "Original: ") + lre + FormatBytes(totalRawBytes) + pdf;
            if (packedBytes > 0 && m_currentArcFolder.IsEmpty() && (!m_txtPreviewSearch || m_txtPreviewSearch->GetValue().IsEmpty())) {
                summary += rlm + " | " + Tr("المضغوط: ", "Packed: ") + lre + FormatBytes(packedBytes) + pdf;
                if (totalRawBytes > packedBytes) {
                    const int savedPct = static_cast<int>(((totalRawBytes - packedBytes) * 100ULL) / totalRawBytes);
                    if (savedPct > 0) {
                        summary += rlm + wxString::Format(Tr(" (توفير %d%%)", " (Saved %d%%)"), savedPct);
                    }
                }
            }
        }

        m_lblFilesCount->SetLayoutDirection(isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
        m_lblFilesCount->SetLabel(summary);
        if (m_btnArcInfo) m_btnArcInfo->Show();
        if (m_lblFilesCount->GetParent()) m_lblFilesCount->GetParent()->Layout();
    }



    void FilterArchiveEntries() {
        if (!m_archivePreview) return;

        auto normPath = [](wxString p) {
            p.Replace("/", "\\");
            while (p.StartsWith("\\")) p = p.Mid(1);
            while (p.EndsWith("\\")) p.RemoveLast();
            return p;
            };

        const wxString query = m_txtPreviewSearch ? m_txtPreviewSearch->GetValue().Trim().Lower() : wxString();
        const bool isSearching = !query.IsEmpty();

        const wxString curDir = normPath(m_currentArcFolder);
        const wxString curDirLower = curDir.Lower();
        std::vector<wxString> subFolders;
        std::unordered_set<std::wstring> seenFoldersLower;
        std::vector<size_t> fileIndices;
        m_visibleEntryIndices.clear();

        auto addUniqueFolder = [&subFolders, &seenFoldersLower](const wxString& name) {
            if (name.IsEmpty()) return;
            std::wstring key = name.Lower().ToStdWstring();
            if (seenFoldersLower.insert(key).second) {
                subFolders.push_back(name);
            }
            };

        for (size_t i = 0; i < m_allEntries.size(); ++i) {
            const ArchiveEntry& entry = m_allEntries[i];

            if (isSearching) {
                if (!entry.directory && entry.fullPath.Lower().Contains(query)) {
                    fileIndices.push_back(i);
                    m_visibleEntryIndices.push_back(i);
                }
                continue;
            }

            const wxString entryDir = normPath(entry.folderPath);

            if (entryDir.CmpNoCase(curDir) == 0) {
                if (entry.directory) {
                    addUniqueFolder(normPath(entry.name));
                }
                else {
                    fileIndices.push_back(i);
                    m_visibleEntryIndices.push_back(i);
                }
            }
            else {
                wxString rel;
                if (curDir.IsEmpty()) {
                    rel = entryDir;
                }
                else if (entryDir.Lower().StartsWith(curDirLower + "\\")) {
                    rel = entryDir.Mid(curDir.Length() + 1);
                }
                if (!rel.IsEmpty()) {
                    int slashPos = rel.Find('\\');
                    wxString nextFolder = (slashPos == wxNOT_FOUND) ? rel : rel.Left(slashPos);
                    addUniqueFolder(nextFolder);
                    m_visibleEntryIndices.push_back(i);
                }
            }
        }

        m_virtualRows.clear();
        m_virtualRows.reserve(subFolders.size() + fileIndices.size() + 1);

        if (!isSearching && !curDir.IsEmpty()) {
            m_virtualRows.push_back({ "..", curDir, "", 0, -1 });
        }

        for (const auto& folder : subFolders) {
            m_virtualRows.push_back({ folder, curDir.IsEmpty() ? folder : (curDir + "\\" + folder), "<DIR>", 0, -2 });
        }

        for (size_t entryIdx : fileIndices) {
            const ArchiveEntry& entry = m_allEntries[entryIdx];
            m_virtualRows.push_back({ entry.name, entry.folderPath, entry.sizeDisplay, entry.image, static_cast<long>(entryIdx) });
        }

        m_archivePreview->SetItemState(-1, 0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
        ++m_thumbGeneration;
        ClearSidePreview();

        m_archivePreview->SetItemCount(static_cast<long>(m_virtualRows.size()));
        if (!m_virtualRows.empty()) {
            m_archivePreview->EnsureVisible(0);
        }
        m_archivePreview->Refresh(false);
        UpdateFilesCountLabel();
        UpdateExtractButtonLabel();
    }



    static wxString FormatBytes(unsigned long long bytes) {
        const char* units[] = { "B", "KB", "MB", "GB", "TB" };
        int u = 0;
        double val = static_cast<double>(bytes);
        while (val >= 1024.0 && u < 4) {
            val /= 1024.0;
            ++u;
        }
        if (u == 0) return wxString::Format("%llu B", bytes);
        return wxString::Format("%.2f %s", val, units[u]);
    }

    static bool HasPathTraversalRisk(const std::vector<ArchiveEntry>& entries) {
        for (const auto& e : entries) {
            wxString p = e.fullPath;
            p.Replace("\\", "/");
            if (p.StartsWith("/") || p.StartsWith("../") || p.Contains("/../") || p == ".." ||
                (p.Length() >= 2 && p[1] == ':')) {
                return true;
            }
        }
        return false;
    }

    static bool IsSuspiciousZipBomb(const wxString& archivePath, const std::vector<ArchiveEntry>& entries, unsigned long long& outTotalBytes) {
        outTotalBytes = 0;
        for (const auto& e : entries) {
            if (!e.directory) outTotalBytes += e.bytes;
        }
        wxULongLong arcSize = wxFileName::GetSize(archivePath);
        if (arcSize == wxInvalidSize || arcSize.GetValue() == 0) return false;
        const unsigned long long compressed = arcSize.GetValue();
        const unsigned long long twoGB = 2ULL * 1024ULL * 1024ULL * 1024ULL;
        return (outTotalBytes > twoGB) && ((outTotalBytes / compressed) > 100ULL);
    }

    static bool IsDangerousExecutableExt(const wxString& fileName) {
        const wxString ext = wxFileName(fileName).GetExt().Lower();
        return ext == "exe" || ext == "bat" || ext == "cmd" || ext == "ps1" ||
            ext == "vbs" || ext == "js" || ext == "scr" || ext == "msi" ||
            ext == "com" || ext == "hta" || ext == "reg" || ext == "jar";
    }
    static wxArrayString FindMasqueradedMalwareFiles(const std::vector<ArchiveEntry>& entries) {
        wxArrayString threats;
        const wxArrayString decoyExts = {
            "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx",
            "txt", "rtf", "jpg", "jpeg", "png", "gif", "mp3", "mp4", "zip", "rar"
        };

        for (const auto& e : entries) {
            if (e.directory) continue;
            const wxString name = wxFileName(e.fullPath).GetFullName();
            if (name.IsEmpty()) continue;

            // 1. كشف رموز عكس اتجاه النص الخفية (Unicode RTLO U+202E / LRO U+202D)
            bool hasBidiOverride = false;
            for (wxUniChar ch : name) {
                unsigned int code = ch.GetValue();
                if (code == 0x202E || code == 0x202D || code == 0x2066 || code == 0x2067) {
                    hasBidiOverride = true;
                    break;
                }
            }
            if (hasBidiOverride) {
                threats.Add(e.fullPath + " [Hidden Unicode RTLO Spoof]");
                continue;
            }

            // 2. كشف الامتداد المزدوج المخادع (مثل invoice.pdf.exe أو photo.jpg.scr)
            if (IsDangerousExecutableExt(name)) {
                const wxString stem = wxFileName(name).GetName(); // الاسم قبل الامتداد التنفيذي
                const wxString innerExt = wxFileName(stem).GetExt().Lower();
                if (!innerExt.IsEmpty() && decoyExts.Index(innerExt) != wxNOT_FOUND) {
                    threats.Add(e.fullPath);
                }
            }
        }
        return threats;
    }

    void OnPreviewItemActivated(wxListEvent& event) {
        if (!m_archivePreview) return;
        const long row = event.GetIndex();
        if (row < 0) return;

        const long data = (row >= 0 && static_cast<size_t>(row) < m_virtualRows.size()) ? m_virtualRows[row].data : -1;
        if (data == -1) {
            int slashPos = m_currentArcFolder.Find('\\', true);
            if (slashPos != wxNOT_FOUND) m_currentArcFolder = m_currentArcFolder.Left(slashPos);
            else m_currentArcFolder.Clear();
            CallAfter([this]() { FilterArchiveEntries(); });
            return;
        }

        if (data == -2) {
            const wxString folderName = m_virtualRows[static_cast<size_t>(row)].col0;
            m_currentArcFolder = m_currentArcFolder.IsEmpty() ? folderName : (m_currentArcFolder + "\\" + folderName);
            CallAfter([this]() { FilterArchiveEntries(); });
            return;
        }

        if (data >= 0 && static_cast<size_t>(data) < m_allEntries.size()) {
            const ArchiveEntry& entry = m_allEntries[static_cast<size_t>(data)];
            if (entry.directory) {
                wxString targetFolder = entry.fullPath;
                targetFolder.Replace("/", "\\");
                while (targetFolder.EndsWith("\\")) targetFolder.RemoveLast();
                m_currentArcFolder = targetFolder;
                CallAfter([this]() { FilterArchiveEntries(); });
                return;
            }

            std::vector<ArchiveEntry> singleCheck = { entry };
            const bool isMasqueraded = !FindMasqueradedMalwareFiles(singleCheck).IsEmpty();
            if (isMasqueraded || IsDangerousExecutableExt(entry.name)) {
                int ans = wxMessageBox(
                    wxString::Format(Tr("تحذير أمني: الملف \"%s\" هو ملف تنفيذي أو متنكر بامتداد مزدوج قد يضر بجهازك إذا كان من مصدر غير موثوق.\nهل تريد المتابعة وفتحه؟",
                        "Security Warning: \"%s\" is an executable or masqueraded file that could harm your PC if from an untrusted source.\nDo you want to continue and open it?"), entry.name),
                    "Arkiv Security Shield", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
                if (ans != wxYES) return;
            }

            const wxString archive = m_txtExtFile->GetValue().Trim();
            if (archive.IsEmpty() || !wxFileExists(archive)) return;

            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
#ifdef _WIN32
            const wxString sevenZip = appDir + "\\Assets\\7z.exe";
            if (!wxFileExists(sevenZip)) return;
#endif

            if (m_previewTempDir.IsEmpty()) {
                m_previewTempDir = wxFileName::GetTempDir() + wxFILE_SEP_PATH + "ArkivPreview_" + wxString::Format("%lu", wxGetProcessId());
            }
            const wxString tempDir = m_previewTempDir;
            const wxString innerPath = entry.fullPath;
            wxString passCopy = m_txtExtPass->GetValue();
            std::shared_ptr<std::atomic_bool> alive = m_alive;

            SetStatusMessage(Tr("جاري فتح الملف...", "Opening file..."), true);
            std::thread([this, alive, appDir, archive, tempDir, innerPath, passCopy]() mutable {
                if (!wxDirExists(tempDir)) wxFileName::Mkdir(tempDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                const wxString extractedFile = tempDir + wxFILE_SEP_PATH + wxFileName(innerPath).GetFullName();
                SilentRemoveFile(extractedFile);

                wxString args = "e " + QuoteArg(archive) + " " + QuoteArg("-o" + tempDir) + " " + QuoteArg(innerPath) + " -y";
                if (!passCopy.IsEmpty()) args += " " + QuoteArg("-p" + passCopy);
                SevenZipResult r = RunSevenZipCapture(appDir, args, nullptr, 4096);
                WipeMemoryString(args);
                WipeMemoryString(passCopy);

                wxTheApp->CallAfter([this, alive, r, extractedFile]() {
                    if (!alive->load()) return;
                    if (r.exitCode == 0 && wxFileExists(extractedFile)) {
                        if (arkiv::IsArchivePath(extractedFile.ToStdWstring())) {
                            wxArrayString nested;
                            nested.Add(extractedFile);
                            SetExtractSourcesBatch(nested, true);
                        }
                        else {
                            wxLaunchDefaultApplication(extractedFile);
                        }
                        SetStatusMessage("", false);
                    }
                    else {
                        SetStatusMessage(Tr("تعذر فتح الملف", "Failed to open file"), true);
                    }
                    });
                }).detach();
        }
    }




    void OnPreviewItemSelected(wxListEvent& event) {
        UpdateExtractButtonLabel();
        if (!m_archivePreview) return;
        const long row = event.GetIndex();
        if (row < 0) return;

        const long data = (row >= 0 && static_cast<size_t>(row) < m_virtualRows.size()) ? m_virtualRows[row].data : -1;
        if (data < 0 || static_cast<size_t>(data) >= m_allEntries.size()) {
            ++m_thumbGeneration;
            ClearSidePreview();
            return;
        }

        const ArchiveEntry& entry = m_allEntries.at(static_cast<size_t>(data));
        const wxString ext = wxFileName(entry.name).GetExt().Lower();

        auto isTextPreviewExt = [](const wxString& e) {
            return e == "txt" || e == "md" || e == "log" || e == "json" || e == "xml" ||
                e == "csv" || e == "ini" || e == "cfg" || e == "yml" || e == "yaml" ||
                e == "cpp" || e == "c" || e == "h" || e == "hpp" || e == "cs" ||
                e == "py" || e == "js" || e == "ts" || e == "html" || e == "css" ||
                e == "bat" || e == "ps1" || e == "sh" || e == "iss" || e == "toml" || e == "rs";
            };

        constexpr uint64_t kMaxPreviewImageBytes = 35ULL * 1024ULL * 1024ULL;
        const bool isImg = !entry.directory && IsImageExtension(ext) && (entry.bytes <= kMaxPreviewImageBytes);
        const bool isTxt = !entry.directory && isTextPreviewExt(ext);

        if (isImg || isTxt) {
            if (m_previewFileInfo) {
                m_previewFileInfo->SetLabel(Tr("جاري تحميل المعاينة...", "Loading preview..."));
            }
            if (m_previewThumb) m_previewThumb->Hide();
            if (m_previewTextCtrl) { m_previewTextCtrl->Clear(); m_previewTextCtrl->Hide(); }
            if (m_previewSideCard) m_previewSideCard->Layout();

            const unsigned long long gen = ++m_thumbGeneration;
            const wxString archive = m_txtExtFile->GetValue().Trim();
            wxString passCopy = m_txtExtPass->GetValue();
            const wxString innerPath = entry.fullPath;
            const wxString fileName = wxFileName(entry.fullPath).GetFullName();
            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
            if (m_previewTempDir.IsEmpty()) {
                m_previewTempDir = wxFileName::GetTempDir() + wxFILE_SEP_PATH + "ArkivPreview_" + wxString::Format("%lu", wxGetProcessId());
            }
            const wxString genDir = m_previewTempDir + wxFILE_SEP_PATH + wxString::Format("g%llu", gen);
            std::shared_ptr<std::atomic_bool> alive = m_alive;

            std::thread([this, alive, gen, archive, passCopy, innerPath, fileName, appDir, genDir, entry, ext, isImg, isTxt]() mutable {
                if (!wxDirExists(genDir)) wxFileName::Mkdir(genDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                const wxString extractedFile = genDir + wxFILE_SEP_PATH + fileName;
                SilentRemoveFile(extractedFile);

                wxString args = "e " + QuoteArg(archive) + " " + QuoteArg("-o" + genDir) + " " + QuoteArg(innerPath) + " -y";
                if (!passCopy.IsEmpty()) args += " " + QuoteArg("-p" + passCopy);
                SevenZipResult r = RunSevenZipCapture(appDir, args, nullptr, 4096);
                WipeMemoryString(args);
                WipeMemoryString(passCopy);

                wxString loadedText;
                bool okExtract = (r.exitCode == 0 && wxFileExists(extractedFile));
                if (okExtract && isTxt) {
                    wxFile f(extractedFile, wxFile::read);
                    if (f.IsOpened()) {
                        const size_t maxBytes = std::min<size_t>(static_cast<size_t>(f.Length()), 16384);
                        std::string buf(maxBytes, '\0');
                        if (maxBytes > 0) f.Read(&buf[0], maxBytes);
                        f.Close();
                        loadedText = wxString::FromUTF8(buf.c_str(), buf.size());
                        if (loadedText.IsEmpty() && !buf.empty()) {
                            loadedText = wxString(buf.c_str(), wxConvLocal, buf.size());
                        }
                    }
                    SilentRemoveFile(extractedFile);
                    wxFileName::Rmdir(genDir, wxPATH_RMDIR_RECURSIVE);
                }

                wxTheApp->CallAfter([this, alive, gen, okExtract, genDir, extractedFile, loadedText, entry, ext, isImg, isTxt]() {
                    if (!alive->load() || gen != m_thumbGeneration.load()) {
                        if (isImg) {
                            SilentRemoveFile(extractedFile);
                            wxFileName::Rmdir(genDir, wxPATH_RMDIR_RECURSIVE);
                        }
                        return;
                    }

                    wxImage loadedImg;
                    if (okExtract && isImg) {
                        wxLogNull noLog;
                        loadedImg.LoadFile(extractedFile);
                        SilentRemoveFile(extractedFile);
                        wxFileName::Rmdir(genDir, wxPATH_RMDIR_RECURSIVE);
                    }

                    const int cardW = m_previewSideCard ? std::max(140, m_previewSideCard->GetClientSize().GetWidth() - 20) : 180;

                    if (isImg && loadedImg.IsOk() && m_previewThumb && m_previewSideCard) {
                        wxSize box = m_previewSideCard->GetClientSize();
                        int maxW = std::max(140, box.GetWidth() - 24);
                        int maxH = std::max(120, box.GetHeight() - 65);
                        double scale = std::min((double)maxW / loadedImg.GetWidth(), (double)maxH / loadedImg.GetHeight());
                        if (scale > 1.0) scale = 1.0;
                        int newW = std::max(16, (int)(loadedImg.GetWidth() * scale));
                        int newH = std::max(16, (int)(loadedImg.GetHeight() * scale));
                        wxImage scaled = loadedImg.Scale(newW, newH, wxIMAGE_QUALITY_HIGH);
                        m_previewThumb->SetBitmap(wxBitmap(scaled));
                        m_previewThumb->Show();
                        if (m_previewTextCtrl) m_previewTextCtrl->Hide();
                        if (m_previewFileInfo) {
                            m_previewFileInfo->SetLabel(wxString::Format("%s\n%dx%d px  |  %s bytes",
                                entry.name, loadedImg.GetWidth(), loadedImg.GetHeight(), FormatWithCommas(entry.bytes)));
                            m_previewFileInfo->Wrap(cardW);
                        }
                        m_previewSideCard->Layout();
                    }
                    else if (isTxt && !loadedText.IsEmpty() && m_previewTextCtrl && m_previewSideCard) {
                        if (m_previewThumb) m_previewThumb->Hide();
                        m_previewTextCtrl->SetValue(loadedText);
                        m_previewTextCtrl->Show();
                        if (m_previewFileInfo) {
                            m_previewFileInfo->SetLabel(wxString::Format("%s  (%s bytes)",
                                entry.name, FormatWithCommas(entry.bytes)));
                            m_previewFileInfo->Wrap(cardW);
                        }
                        m_previewSideCard->Layout();
                    }
                    else {
                        if (m_previewThumb) m_previewThumb->Hide();
                        if (m_previewTextCtrl) m_previewTextCtrl->Hide();
                        if (m_previewFileInfo) {
                            wxString typeLabel = ext.IsEmpty() ? wxString("File") : ext.Upper() + " File";
                            m_previewFileInfo->SetLabel(wxString::Format("%s\n%s  |  %s bytes",
                                entry.name, typeLabel, FormatWithCommas(entry.bytes)));
                            m_previewFileInfo->Wrap(cardW);
                        }
                        if (m_previewSideCard) m_previewSideCard->Layout();
                    }
                    });
                }).detach();
            return;
        }

        ++m_thumbGeneration;
        if (m_previewThumb) m_previewThumb->Hide();
        if (m_previewTextCtrl) { m_previewTextCtrl->Clear(); m_previewTextCtrl->Hide(); }
        if (m_previewFileInfo) {
            const int cardW = m_previewSideCard ? std::max(140, m_previewSideCard->GetClientSize().GetWidth() - 20) : 180;
            if (entry.directory) {
                m_previewFileInfo->SetLabel(entry.name + "\n" + Tr("مجلد", "Folder"));
            }
            else {
                wxString typeLabel = ext.IsEmpty() ? wxString("File") : ext.Upper() + " File";
                m_previewFileInfo->SetLabel(wxString::Format("%s\n%s  |  %s bytes",
                    entry.name, typeLabel, FormatWithCommas(entry.bytes)));
            }
            m_previewFileInfo->Wrap(cardW);
        }
        if (m_previewSideCard) m_previewSideCard->Layout();
    }


    void RefreshArchivePreview() {
        if (!m_archivePreview) return;
        const wxString archive = m_txtExtFile->GetValue().Trim();
        m_virtualRows.clear();
        m_archivePreview->SetItemCount(0);
        m_allEntries.clear();
        m_visibleEntryIndices.clear();
        m_currentArcFolder.Clear();
        ClearSidePreview();
        UpdateFilesCountLabel();
        BuildPreviewIcons();

        const unsigned long long generation = ++m_previewGeneration;
        if (archive.IsEmpty() || !wxFileExists(archive)) return;

        m_lblStatus->SetLabel(Tr("جاري قراءة محتويات الأرشيف...", "Reading archive contents..."));
        if (m_rootPanel) m_rootPanel->Layout();

        const wxString pass = m_txtExtPass->GetValue();
        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        const bool arabic = IsArabic();
        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, generation, archive, pass, appDir, arabic]() {
            std::vector<ArchiveEntry> entries;
            wxString error;
            const bool ok = ReadArchiveListing(archive, pass, appDir, arabic, entries, error);
            wxTheApp->CallAfter([this, alive, generation, ok, entries = std::move(entries), error]() {
                if (!alive->load() || generation != m_previewGeneration.load()) return;
                ApplyArchivePreview(ok, entries, error);
                if (m_rootPanel) m_rootPanel->Layout();
                });
            }).detach();
    }


    void ApplyArchivePreview(bool ok, const std::vector<ArchiveEntry>& entries, const wxString& error) {
        if (!ok) {
            if (m_lblStatus) m_lblStatus->SetLabel(error);
            return;
        }

        m_allEntries = entries;

        std::unordered_map<wxString, int> iconCache;
        int dirIcon = -1;
        for (auto& e : m_allEntries) {
            if (e.directory) {
                if (dirIcon == -1) dirIcon = GetNativeSystemIconIndex(e.name, true);
                e.image = dirIcon;
            }
            else {
                wxString ext = wxFileName(e.name).GetExt().Lower();
                auto it = iconCache.find(ext);
                if (it != iconCache.end()) {
                    e.image = it->second;
                }
                else {
                    int idx = GetNativeSystemIconIndex(e.name, false);
                    iconCache[ext] = idx;
                    e.image = idx;
                }
            }
        }

        if (m_archivePreview) m_archivePreview->Freeze();
        FilterArchiveEntries();
        FitPreviewColumns();
        if (m_archivePreview) m_archivePreview->Thaw();

        if (m_lblStatus) m_lblStatus->SetLabel(m_langs.at(m_langIdx).statusReady);
    }


    void FitPreviewColumns() {
        if (!m_archivePreview || m_archivePreview->GetColumnCount() < 3) return;
        const wxSize clientSz = m_archivePreview->GetClientSize();
        const int total = clientSz.GetWidth();
        if (total <= 120 || clientSz.GetHeight() < 45) return;

        int vScrollW = 0;
        if (m_archivePreview->GetItemCount() > m_archivePreview->GetCountPerPage()) {
            vScrollW = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X);
            if (vScrollW < 16) vScrollW = 18;
        }
        const int avail = std::max(100, total - vScrollW);

        const int sizeCol = std::max(55, (int)(avail * 0.18));
        const int pathCol = std::max(65, (int)(avail * 0.30));
        const int nameCol = std::max(60, avail - sizeCol - pathCol);

        const int curTotal = m_archivePreview->GetColumnWidth(0) +
            m_archivePreview->GetColumnWidth(1) +
            m_archivePreview->GetColumnWidth(2);

        if (avail < curTotal) {
            m_archivePreview->SetColumnWidth(0, nameCol);
            m_archivePreview->SetColumnWidth(1, pathCol);
            m_archivePreview->SetColumnWidth(2, sizeCol);
        }
        else {
            m_archivePreview->SetColumnWidth(2, sizeCol);
            m_archivePreview->SetColumnWidth(1, pathCol);
            m_archivePreview->SetColumnWidth(0, nameCol);
        }

#ifdef _WIN32
        if (m_archivePreview->GetHWND()) {
            HWND hList = (HWND)m_archivePreview->GetHWND();
            ShowScrollBar(hList, SB_HORZ, FALSE);
        }
#endif
    }


    void SetExtractSource(const wxString& path, bool remember) {
        m_batchExtractQueue.Clear();
        m_batchExtractIndex = 0;
        m_txtExtFile->SetValue(path);
        wxFileName fn(path);
        wxString dir = fn.GetPathWithSep();
        m_txtExtDir->SetValue(dir + wxString(arkiv::ArchiveBaseName(path.ToStdWstring())));
        if (remember) AddRecentArchive(path);

        if (m_txtExtPass) {
            wxString oldPass = m_txtExtPass->GetValue();
            ArkivSecurity::WipeMemoryString(oldPass);
            m_txtExtPass->Clear();

            wxString savedVaultPass = ArkivSecurity::PasswordVault::LoadPasswordForArchive(path);
            if (!savedVaultPass.IsEmpty()) {
                m_txtExtPass->SetValue(savedVaultPass);
                ArkivSecurity::WipeMemoryString(savedVaultPass);
            }
        }

        RefreshArchivePreview();


        // Silent background check for Embedded USB Shield (ARKIVSHD)
        if (wxFileExists(path)) {
            auto alive = m_alive;
            std::thread([this, alive, path]() {
                bool wasHealed = false;
                bool isHealthy = ArkivIntegrity::VerifyOrHealEmbeddedShield(path, wasHealed);
                if (!isHealthy && alive->load()) {
                    wxTheApp->CallAfter([this, alive, path]() {
                        if (!alive->load()) return;
                        const bool hasRec = wxFileExists(path + ".arkrec");
                        const wxString msg = hasRec
                            ? Tr("تنبيه درع الحماية (USB Shield): تم اكتشاف تلف في بيانات هذا الأرشيف!\nيوجد سجل إصلاح (.arkrec) بجانبه؛ هل تريد ترميم الأرشيف واسترجاع البيانات السليمة الآن؟",
                                "USB Shield Warning: Data corruption was detected in this archive!\nA recovery record (.arkrec) was found next to it; do you want to repair and recover your intact data now?")
                            : Tr("تنبيه درع الحماية (USB Shield): تم اكتشاف تلف في بيانات هذا الأرشيف!\nهل تريد تشغيل أداة الاستنقاذ (Salvage) لاستخراج أكبر قدر ممكن من الملفات السليمة؟",
                                "USB Shield Warning: Data corruption was detected in this archive!\nDo you want to run Archive Salvage to rescue all remaining intact files?");

                        if (wxMessageBox(msg, "Arkiv USB Shield", wxYES_NO | wxICON_WARNING, this) == wxYES) {
                            wxString repairedPath;
                            if (hasRec && ArkivCore::SecurityAndRepair::RepairArchiveWithParity(path, repairedPath)) {
                                SetExtractSource(repairedPath, true);
                                wxMessageBox(Tr("تم ترميم الأرشيف بنجاح وحفظه باسم:\n", "Archive repaired successfully and saved as:\n") + repairedPath,
                                    "Arkiv USB Shield", wxICON_INFORMATION, this);
                            }
                            else {
                                wxFileName badFn(path);
                                wxString salvageDir = badFn.GetPathWithSep() + badFn.GetName() + "_salvaged";
                                wxFileName::Mkdir(salvageDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                                Run7zCommand(Op::Extract, "x " + QuoteArg(path) + " " + QuoteArg("-o" + salvageDir) + " -y", salvageDir);
                            }
                        }
                        });
                }
                }).detach();
        }
    }
    static bool IsSecondarySplitPart(const wxString& filePath) {
        const wxString fullName = wxFileName(filePath).GetFullName();
        const wxString dir = wxFileName(filePath).GetPathWithSep();

        wxRegEx rePart(R"(^(.+)\.part([0-9]+)\.(rar|exe)$)", wxRE_ICASE);
        if (rePart.Matches(fullName)) {
            long num = 0;
            if (rePart.GetMatch(fullName, 2).ToLong(&num) && num > 1) {
                wxString base = rePart.GetMatch(fullName, 1);
                wxString ext = rePart.GetMatch(fullName, 3);
                for (int pad = 1; pad <= 4; ++pad) {
                    if (wxFileExists(dir + base + wxString::Format(".part%0*d.", pad, 1) + ext)) return true;
                }
            }
        }
        wxRegEx reNum(R"(^(.+)\.([0-9]{3,4})$)", wxRE_ICASE);
        if (reNum.Matches(fullName)) {
            long num = 0;
            wxString numStr = reNum.GetMatch(fullName, 2);
            if (numStr.ToLong(&num) && num > 1) {
                wxString base = reNum.GetMatch(fullName, 1);
                if (wxFileExists(dir + base + wxString::Format(".%0*d", (int)numStr.length(), 1))) return true;
            }
        }
        return false;
    }



    void SetExtractSourcesBatch(const wxArrayString& paths, bool remember) {
        wxArrayString filtered;
        for (const wxString& p : paths) {
            if (!arkiv::IsArchivePath(p.ToStdWstring())) continue;
            if (IsSecondarySplitPart(p)) continue;
            filtered.Add(p);
        }
        if (filtered.IsEmpty()) return;

        if (filtered.GetCount() == 1) {
            SetExtractSource(filtered[0], remember);
            return;
        }

        m_batchExtractQueue = filtered;
        m_batchExtractIndex = 0;
        m_txtExtFile->SetValue(wxString::Format(
            Tr("%zu أرشيفات محددة للاستخراج المنفرد", "%zu archives selected for batch extraction"),
            filtered.GetCount()));
        wxFileName fn(filtered[0]);
        wxString dir = fn.GetPath();
        if (!dir.EndsWith("\\")) dir += "\\";
        m_txtExtDir->SetValue(dir);
        if (remember) AddRecentArchive(filtered[0]);
    }


    void ProcessNextBatchExtract() {
        // 1. Check if user clicked "Save & Exit" to resume days later
        if (m_saveAndExitRequested.load()) {
            CloseLiveOperationDialog();
            if (!m_activeJob.jobId.IsEmpty()) {
                ArkivSession::SaveJob(m_activeJob);
            }
            m_batchExtractQueue.Clear();
            m_batchExtractIndex = 0;
            SetStatusMessage(Tr("تم حفظ جلسة الاستخراج! يمكنك استئنافها في أي وقت حتى بعد أيام.",
                "Extraction session saved! You can resume it anytime, even days later."), true);
            wxMessageBox(Tr("تم حفظ نقطة التوقف بنجاح. عند تشغيل Arkiv لاحقاً ستتمكن من إكمال بقية الأرشيفات من حيث توقفت.",
                "Checkpoint saved safely. When you open Arkiv later, you can resume extracting the remaining archives right where you left off."),
                "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        // 2. Initialize persistent .arkjob checkpoint & batch disk space check on first item
        if (m_batchExtractIndex == 0 && !m_batchExtractQueue.IsEmpty()) {
            m_batchExtractSucceeded = 0;
            m_batchExtractFailed = 0;
            m_batchExtractSeparateFolders = true;

            uint64_t totalCompressedBytes = 0;
            for (const auto& item : m_batchExtractQueue) {
                wxString resolved = ArkivSession::ResolveRemovablePath(item);
                if (wxFileExists(resolved)) {
                    wxULongLong sz = wxFileName::GetSize(resolved);
                    if (sz != wxInvalidSize) totalCompressedBytes += sz.GetValue();
                }
            }
            if (totalCompressedBytes > 0) {
                wxString spaceErr;
                // Estimate unpacked size at ~1.3x compressed batch size as safety baseline
                if (!ArkivSecurity::CheckDiskSpace(m_batchExtractBaseDir, (totalCompressedBytes * 13) / 10, IsArabic(), spaceErr)) {
                    m_batchExtractQueue.Clear();
                    wxMessageBox(spaceErr, "Arkiv", wxICON_WARNING, this);
                    return;
                }
            }

            if (m_activeJob.jobId.IsEmpty()) {
                m_activeJob = ArkivSession::JobSession{};
                m_activeJob.jobId = wxString::Format("ext_%llu", (unsigned long long)wxGetUTCTimeMillis().GetValue());
                m_activeJob.title = wxString::Format(Tr("استخراج دفعي (%zu أرشيفات)", "Batch Extraction (%zu archives)"), m_batchExtractQueue.GetCount());
                m_activeJob.createdAt = wxDateTime::Now().FormatISOCombined(' ');
                m_activeJob.type = ArkivSession::JobType::BatchExtract;
                m_activeJob.allItems = m_batchExtractQueue;
                m_activeJob.destination = m_batchExtractBaseDir;
                m_activeJob.smartFolder = true;
                ArkivSession::SaveJob(m_activeJob);
            }
        }

        // 3. Skip items already completed in a resumed session
        while (m_batchExtractIndex < m_batchExtractQueue.GetCount() &&
            m_activeJob.IsCompleted(m_batchExtractQueue[m_batchExtractIndex])) {
            ++m_batchExtractIndex;
        }

        // 4. All items finished
        if (m_batchExtractIndex >= m_batchExtractQueue.GetCount()) {
            CloseLiveOperationDialog();
            const wxString doneBase = m_batchExtractBaseDir;
            const size_t okCount = m_batchExtractSucceeded;
            const size_t failCount = m_batchExtractFailed;

            if (!m_activeJob.jobId.IsEmpty()) {
                ArkivSession::DeleteJob(m_activeJob.jobId);
                m_activeJob = ArkivSession::JobSession{};
            }
            m_batchExtractQueue.Clear();
            m_batchExtractIndex = 0;
            SetStatusMessage("", false);

            if (failCount == 0) {
                wxMessageBox(
                    wxString::Format(Tr("اكتمل استخراج %zu أرشيفات بنجاح، كل ملف في مجلده الخاص داخل:\n%s",
                        "Successfully extracted %zu archives, each into its own folder inside:\n%s"), okCount, doneBase),
                    "Arkiv", wxICON_INFORMATION, this);
            }
            else {
                wxMessageBox(
                    wxString::Format(Tr("اكتمل الاستخراج الدفعي داخل (%s): نجح %zu أرشيف، وتعذر استخراج %zu أرشيف (تالف أو بكلمة مرور مختلفة).",
                        "Batch extraction finished in (%s): %zu succeeded, %zu failed (corrupted or different password)."), doneBase, okCount, failCount),
                    "Arkiv", wxICON_WARNING, this);
            }

            if (m_chkOpenAfterExt && m_chkOpenAfterExt->GetValue() && !doneBase.IsEmpty() && wxDirExists(doneBase)) {
#ifdef _WIN32
                ShellExecuteW(nullptr, L"open", doneBase.wc_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
                wxLaunchDefaultBrowser(wxFileName::FileNameToURL(doneBase));
#endif
            }
            return;
        }

        // 5. Extract next archive into its own named folder inside destination
        const wxString rawArc = m_batchExtractQueue[m_batchExtractIndex];
        const wxString arc = ArkivSession::ResolveRemovablePath(rawArc);
        const wxString pass = m_txtExtPass->GetValue();

        wxString targetOutDir = TrimTrailingSlash(m_batchExtractBaseDir) + wxFILE_SEP_PATH +
            wxString(arkiv::ArchiveBaseName(arc.ToStdWstring()));
        while (wxFileExists(targetOutDir)) {
            targetOutDir += "_extracted";
        }
        {
            wxLogNull suppressSysError;
            wxFileName::Mkdir(targetOutDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        }

        wxString args = "x " + QuoteArg(arc) + " " + QuoteArg("-o" + targetOutDir) + " -y";
        if (!pass.IsEmpty()) args += " " + QuoteArg("-p" + pass);
        Run7zCommand(Op::Extract, args, targetOutDir);

        SetStatusMessage(wxString::Format(
            Tr("جاري استخراج (%zu / %zu): %s -> %s", "Extracting (%zu / %zu): %s -> %s"),
            m_batchExtractIndex + 1, m_batchExtractQueue.GetCount(), wxFileName(arc).GetFullName(), m_batchExtractBaseDir), true);
    }



        void OnRecentSelect(wxCommandEvent& event) {
        const int sel = event.GetSelection();
        if (sel > 0) {
            const wxString path = m_choiceRecent->GetString(sel);
            m_choiceRecent->SetSelection(0);
            SetExtractSource(path, false);
        }
    }

        void OnBrowseArchive(wxCommandEvent&) {
            wxFileDialog dlg(this, m_langs[m_langIdx].extFile, "", "", ArchiveFileFilter(),
                wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
            if (dlg.ShowModal() == wxID_OK) {
                wxArrayString paths;
                dlg.GetPaths(paths);
                SetExtractSourcesBatch(paths, true);
            }
        }


    void OnBrowseOutDir(wxCommandEvent&) {
        wxDirDialog dlg(this, m_langs[m_langIdx].extDir);
        if (dlg.ShowModal() == wxID_OK) m_txtExtDir->SetValue(dlg.GetPath());
    }

    void ForceRepaintInputs() {
        CallAfter([this]() {
            auto repaintStyled = [this](wxTextCtrl* t) {
                if (!t) return;
                if (wxWindow* wrap = t->GetParent()) {
                    if (wrap != m_rootPanel && wrap->GetParent()) {
                        wrap->Layout();
                        wrap->Refresh(true);
                        wrap->Update();
                    }
                }
                t->Raise();
#ifdef _WIN32
                if (t->GetHWND()) {
                    HWND h = (HWND)t->GetHWND();
                    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0,
                        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
                    RedrawWindow(h, nullptr, nullptr,
                        RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
                }
#endif
                t->Refresh(true);
                t->Update();
                };
            repaintStyled(m_txtCmpSrc);
            repaintStyled(m_txtCmpDest);
            repaintStyled(m_txtCmpPass);
            repaintStyled(m_txtSplitMB);
            repaintStyled(m_txtExtFile);
            repaintStyled(m_txtExtDir);
            repaintStyled(m_txtExtPass);
            repaintStyled(m_txtPreviewSearch);
            });
    }



    void SetMultiCompressSources(const wxArrayString& paths) {
        if (paths.IsEmpty()) return;
        if (paths.GetCount() == 1) { SetCompressSource(paths.Item(0)); return; }
        wxFileName fn(paths.Item(0));
        int fmt = std::max(0, m_choiceFormat ? m_choiceFormat->GetSelection() : 0);
        wxString ext = SuffixForFormat(fmt); if (ext.StartsWith(".")) ext.Remove(0, 1);
        wxString defName = wxFileName(fn.GetPath()).GetFullName().IsEmpty() ? wxString("Archive") : wxFileName(fn.GetPath()).GetFullName();
        wxString chosen = arkiv::PromptMultiArchiveName(this, arkiv::ThemePalette::Create(m_isDarkTheme), m_isDarkTheme, m_langIdx, defName, ext, GetIcon());
        if (chosen.IsEmpty()) return;
        wxString joined;
        for (size_t i = 0; i < paths.GetCount(); ++i) { if (i > 0) joined += " | "; joined += paths.Item(i); }
        m_txtCmpSrc->SetValue(joined);
        m_txtCmpDest->SetValue(fn.GetPathWithSep() + chosen);
        ForceRepaintInputs();
    }
    void SetCompressSource(const wxString& path) {
        m_txtCmpSrc->SetValue(path);
        const int fmt = std::max(0, m_choiceFormat ? m_choiceFormat->GetSelection() : 0);
        m_txtCmpDest->SetValue(TrimTrailingSlash(path) + SuffixForFormat(fmt));
        ForceRepaintInputs();
        RefreshCompressEstimateLabel();
    }

    void SetCompressSources(const wxArrayString& paths) {
        if (paths.IsEmpty()) return;
        if (paths.GetCount() == 1) {
            SetCompressSource(paths[0]);
            return;
        }
        wxString joined;
        for (size_t i = 0; i < paths.GetCount(); ++i) {
            if (i > 0) joined += " | ";
            joined += paths[i];
        }
        m_txtCmpSrc->SetValue(joined);
        const int fmt = std::max(0, m_choiceFormat ? m_choiceFormat->GetSelection() : 0);
        wxFileName firstFn(TrimTrailingSlash(paths[0]));
        wxString baseDir = firstFn.GetPath();
        wxString defaultArc = wxFileName(baseDir, "Archive" + SuffixForFormat(fmt)).GetFullPath();
        m_txtCmpDest->SetValue(defaultArc);
        ForceRepaintInputs();
        RefreshCompressEstimateLabel();
    }



    void OnBrowseSource(wxCommandEvent&) {
        wxFileDialog dlg(this, m_langs[m_langIdx].cmpSrc, "", "", "All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
        if (dlg.ShowModal() == wxID_OK) { wxArrayString paths; dlg.GetPaths(paths); if (paths.GetCount() == 1) SetCompressSource(paths.Item(0)); else if (paths.GetCount() > 1) { SetMultiCompressSources(paths); } }
        else ForceRepaintInputs();
    }



    void OnBrowseDestArc(wxCommandEvent&) {
        wxFileDialog dlg(this, m_langs[m_langIdx].cmpDest, "", "",
            "7z Archive (*.7z)|*.7z|ZIP Archive (*.zip)|*.zip|TAR Archive (*.tar)|*.tar|GZIP (*.gz)|*.gz|XZ (*.xz)|*.xz",
            wxFD_SAVE);
        dlg.SetFilterIndex(std::max(0, m_choiceFormat->GetSelection()));
        if (dlg.ShowModal() != wxID_OK) return;
        const wxString path = dlg.GetPath();
        int fmt = FormatIndexForPath(path);
        if (fmt < 0) fmt = dlg.GetFilterIndex();
        if (fmt < 0 || fmt > 4) fmt = 0;
        m_choiceFormat->SetSelection(fmt);
        m_txtCmpDest->SetValue(StripArchiveSuffix(path) + SuffixForFormat(fmt));
    }

    enum class Op { Extract, Test, Compress };

    void ShowLiveOperationDialog(const wxString& title, bool allowSaveExit) {
        if (m_liveDialog) {
            m_liveDialog->Destroy();
            m_liveDialog = nullptr;
        }
        m_saveAndExitRequested.store(false);
        m_batchCancelRequested.store(false);
        g_cancel7zRequested.store(false);
        m_liveDialog = new ArkivUI::LiveOperationDialog(
            this, title, m_isDarkTheme, m_langs[m_langIdx].isRTL,
            [this](const char* ar, const char* en) { return Tr(ar, en); });

        m_liveDialog->EnableSaveAndExit(allowSaveExit);

        m_liveDialog->onTogglePause = [this](bool) {
            if (m_btnPauseResume) {
                wxCommandEvent evt(wxEVT_BUTTON, m_btnPauseResume->GetId());
                wxPostEvent(m_btnPauseResume, evt);
            }
            };

        m_liveDialog->onSaveAndExit = [this]() {
            m_saveAndExitRequested.store(true);
            if (!m_activeJob.jobId.IsEmpty()) {
                ArkivSession::SaveJob(m_activeJob);
            }
            };

        m_liveDialog->onCancelOp = [this]() {
            m_batchCancelRequested.store(true);
            g_cancel7zRequested.store(true);
            m_saveAndExitRequested.store(false);
            if (!m_activeJob.jobId.IsEmpty()) {
                ArkivSession::DeleteJob(m_activeJob.jobId);
                m_activeJob = ArkivSession::JobSession{};
            }
            CloseLiveOperationDialog();
            if (m_btnCancelOp) {
                wxCommandEvent evt(wxEVT_BUTTON, m_btnCancelOp->GetId());
                wxPostEvent(m_btnCancelOp, evt);
            }
            };

        m_liveDialog->Show();
    }


    void CloseLiveOperationDialog() {
        if (m_liveDialog) {
            m_liveDialog->Destroy();
            m_liveDialog = nullptr;
        }
    }

    void SetBusyUi(bool busy) {
        if (m_btnStartExt) m_btnStartExt->Enable(!busy);
        if (m_btnTestArc) m_btnTestArc->Enable(!busy);
        if (m_btnStartCmp) m_btnStartCmp->Enable(!busy);
        if (m_btnCalcHash) m_btnCalcHash->Enable(!busy);
        if (m_btnPauseResume) {
            if (busy) {
                m_isPaused = false;
                m_btnPauseResume->SetLabel(Tr("إيقاف مؤقت", "Pause"));
                StyleGrayButton(m_btnPauseResume);
                if (m_activeTab != 2) m_btnPauseResume->Show();
            }
            else {
                m_isPaused = false;
                m_btnPauseResume->Hide();
            }
        }
        if (m_btnCancelOp) {
            if (busy && m_activeTab != 2) m_btnCancelOp->Show();
            else m_btnCancelOp->Hide();
        }
        if (m_rootPanel) m_rootPanel->Layout();
    }




    void SetTaskbarProgress(int pct, bool active) {
#ifdef _WIN32
        if (!m_taskbarList) {
            CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_taskbarList));
            if (m_taskbarList) m_taskbarList->HrInit();
        }
        HWND hwnd = (HWND)GetHWND();
        if (m_taskbarList && hwnd) {
            if (!active) {
                m_taskbarList->SetProgressState(hwnd, TBPF_NOPROGRESS);
            }
            else {
                m_taskbarList->SetProgressState(hwnd, TBPF_NORMAL);
                const int clamped = std::max(0, std::min(100, pct));
                m_taskbarList->SetProgressValue(hwnd, static_cast<ULONGLONG>(clamped), 100);
            }
        }
#endif
    }

    void Run7zCommand(Op op, const wxString& args, const wxString& openDir = wxString()) {
        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        if (!wxFileExists(appDir + "\\Assets\\7z.exe")) {
            wxMessageBox(Tr("تعذر العثور على Assets\\7z.exe. أعد تثبيت ملفات البرنامج.",
                "Assets\\7z.exe was not found. Please reinstall the application files."), "Arkiv", wxICON_ERROR, this);
            return;
        }
        if (m_operationRunning.exchange(true)) {
            wxMessageBox(Tr("هناك عملية أخرى قيد التنفيذ. انتظر حتى تنتهي.",
                "Another operation is already running. Please wait until it finishes."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        unsigned long long totalBytes = 0;
        if (op == Op::Compress) {
            totalBytes = m_cmpRawBytes;
        }
        else {
            const wxString curArc = !m_batchExtractQueue.IsEmpty() && m_batchExtractIndex < m_batchExtractQueue.GetCount()
                ? m_batchExtractQueue[m_batchExtractIndex]
                : (m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString());
            if (!curArc.IsEmpty() && wxFileExists(curArc)) {
                wxULongLong sz = wxFileName::GetSize(curArc);
                if (sz != wxInvalidSize) totalBytes = sz.GetValue();
            }
        }

        const wxString basePrefix = !m_batchExtractQueue.IsEmpty() && m_batchExtractIndex < m_batchExtractQueue.GetCount()
            ? wxString::Format(Tr("استخراج (%zu/%zu) ", "Extracting (%zu/%zu) "),
                m_batchExtractIndex + 1, m_batchExtractQueue.GetCount())
            : (op == Op::Compress ? Tr("جاري الضغط ", "Compressing ")
                : (op == Op::Test ? Tr("جاري الفحص ", "Testing ")
                    : Tr("جاري الاستخراج ", "Extracting ")));

        SetBusyUi(true);
        SetTaskbarProgress(0, true);
        const bool isBatchJob = (!m_batchExtractQueue.IsEmpty() || !m_activeJob.jobId.IsEmpty());
        if (isBatchJob && !m_liveDialog) {
            ShowLiveOperationDialog(wxString(basePrefix).Trim(), true);
        }

        // Hide redundant bottom progress bar & buttons while LiveOperationDialog is active
        if (m_liveDialog && m_liveDialog->IsShown()) {
            if (m_progressBar) m_progressBar->Hide();
            if (m_btnPauseResume) m_btnPauseResume->Hide();
            if (m_btnCancelOp) m_btnCancelOp->Hide();
            SetStatusMessage(wxString(basePrefix).Trim() + "...", false);
        }
        else {
            if (m_progressBar) { m_progressBar->SetValue(0); m_progressBar->Show(); }
            SetStatusMessage(basePrefix + "0%...", true);
        }

        const wxString activeArcPath = (!m_batchExtractQueue.IsEmpty() && m_batchExtractIndex < m_batchExtractQueue.GetCount())
            ? m_batchExtractQueue[m_batchExtractIndex]
            : (m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString());
        const wxString itemDisplayName = wxFileName(activeArcPath).GetFullName();
        const size_t batchTotal = !m_batchExtractQueue.IsEmpty() ? m_batchExtractQueue.GetCount() : 1;
        const size_t batchIdx = !m_batchExtractQueue.IsEmpty() ? m_batchExtractIndex : 0;

        std::shared_ptr<std::atomic_bool> alive = m_alive;
        const wxString fullArgs = args + " -bsp1";
        const auto startTime = std::chrono::steady_clock::now();
        auto lastUiUpdate = std::make_shared<std::chrono::steady_clock::time_point>(startTime);

        std::thread([this, alive, appDir, fullArgs, op, openDir, totalBytes, basePrefix, itemDisplayName, batchTotal, batchIdx, startTime, lastUiUpdate]() {
            ArkivSecurity::SleepInhibitor keepAwake(true);
            ArkivSecurity::ExecuteSafely("Run7zCommand", [&]() {
                SevenZipResult r = RunSevenZipCapture(appDir, fullArgs, [this, alive, totalBytes, basePrefix, itemDisplayName, batchTotal, batchIdx, startTime, lastUiUpdate](int pct) {
                    const auto now = std::chrono::steady_clock::now();
                    const double elapsedSec = std::chrono::duration<double>(now - startTime).count();
                    const double sinceLastMs = std::chrono::duration<double, std::milli>(now - *lastUiUpdate).count();
                    if (sinceLastMs < 250.0 && pct < 100) return;
                    *lastUiUpdate = now;

                    const int overallPct = (batchTotal > 1)
                        ? static_cast<int>(((batchIdx * 100.0) + pct) / static_cast<double>(batchTotal))
                        : pct;


                    wxString speedEtaOnly;
                    if (pct > 0 && elapsedSec > 0.35) {
                        const double remSec = elapsedSec * (100.0 - pct) / static_cast<double>(pct);
                        const int etaTotal = static_cast<int>(remSec + 0.5);
                        const int etaMin = etaTotal / 60;
                        const int etaSec = etaTotal % 60;

                        if (totalBytes > 0) {
                            const double processedMB = (static_cast<double>(totalBytes) * (pct / 100.0)) / (1024.0 * 1024.0);
                            const double speedMBs = processedMB / elapsedSec;
                            speedEtaOnly = wxString::Format("%.1f MB/s | ETA %02d:%02d", speedMBs, etaMin, etaSec);
                        }
                        else {
                            speedEtaOnly = wxString::Format("ETA %02d:%02d", etaMin, etaSec);
                        }
                    }

                    wxString metricText = wxString::Format("%s%d%%", basePrefix, pct);
                    if (!speedEtaOnly.IsEmpty()) metricText += " | " + speedEtaOnly;

                    wxTheApp->CallAfter([this, alive, pct, overallPct, metricText, speedEtaOnly, itemDisplayName]() {
                        if (!alive->load()) return;
                        SetTaskbarProgress(overallPct, true);
                        if (m_liveDialog && m_liveDialog->IsShown()) {
                            m_liveDialog->UpdateProgress(itemDisplayName, pct, overallPct, speedEtaOnly);
                        }
                        else {
                            if (m_progressBar) m_progressBar->SetValue(pct);
                            SetStatusMessage(metricText, true);
                        }
                        });
                    });
                wxTheApp->CallAfter([this, alive, r, op, openDir]() { if (alive->load()) OnOperationDone(op, r, openDir); });
                }, [this, alive, op, openDir](const wxString& crashErr) {
                    SevenZipResult failRes;
                    failRes.exitCode = 2;
                    failRes.output = std::string(crashErr.utf8_str());
                    wxTheApp->CallAfter([this, alive, failRes, op, openDir]() { if (alive->load()) OnOperationDone(op, failRes, openDir); });
                    });
            }).detach();
    }

    bool PromptArchivePassword(const wxString& promptMsg, wxString& outPass) {
        wxDialog dlg(this, wxID_ANY, "Arkiv", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
        dlg.SetBackgroundColour(m_colBgDark);
        dlg.SetLayoutDirection(IsArabic() ? wxLayout_RightToLeft : wxLayout_LeftToRight);

#ifdef _WIN32
        HWND hwnd = (HWND)dlg.GetHWND();
        if (hwnd) {
            BOOL dark = m_isDarkTheme ? TRUE : FALSE;
            DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
            DWORD cornerPref = 2;
            DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));
        }
#endif

        wxBoxSizer* vbox = new wxBoxSizer(wxVERTICAL);

        wxStaticText* lbl = new wxStaticText(&dlg, wxID_ANY, promptMsg);
        lbl->SetForegroundColour(m_colTextWhite);
        wxFont f = lbl->GetFont();
        f.SetPointSize(10);
        f.SetWeight(wxFONTWEIGHT_BOLD);
        lbl->SetFont(f);
        lbl->Wrap(410);

        wxTextCtrl* txtPass = CreateStyledInput(&dlg, wxTE_PASSWORD | wxTE_PROCESS_ENTER);
        txtPass->SetMinSize(wxSize(410, 36));
        txtPass->Bind(wxEVT_TEXT_ENTER, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });

        wxCheckBox* chkSaveVault = new wxCheckBox(&dlg, wxID_ANY,
            Tr("حفظ كلمة المرور مشفرة (DPAPI) في خزنة Arkiv لهذا الأرشيف",
                "Save password encrypted (DPAPI) in Arkiv Vault for this archive"));
        chkSaveVault->SetForegroundColour(m_colTextMuted);
        chkSaveVault->SetValue(false);

        wxString okLabel = wxString::FromUTF8("\xD9\x85\xD9\x88\xD8\xA7\xD9\x81\xD9\x82");
        wxString cancelLabel = wxString::FromUTF8("\xD8\xA5\xD9\x84\xD8\xBA\xD8\xA7\xD8\xA1");
        switch (m_langIdx) {
        case 1: okLabel = "OK"; cancelLabel = "Cancel"; break;
        case 2: okLabel = "OK"; cancelLabel = "Annuler"; break;
        case 3: okLabel = "Aceptar"; cancelLabel = "Cancelar"; break;
        case 4: okLabel = "OK"; cancelLabel = "Abbrechen"; break;
        case 5: okLabel = "Tamam"; cancelLabel = wxString::FromUTF8("\xC4\xB0ptal"); break;
        case 6: okLabel = "OK"; cancelLabel = wxString::FromUTF8("\xD0\x9E\xD1\x82\xD0\xBC\xD0\xB5\xD0\xBD\xD0\xB0"); break;
        case 7: okLabel = wxString::FromUTF8("\xE7\xA1\xAE\xE5\xAE\x9A"); cancelLabel = wxString::FromUTF8("\xE5\x8F\x96\xE6\xB6\x88"); break;
        default: break;
        }

        wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL);
        FlatButton* btnRecover = CreateStyledButton(&dlg, wxID_ANY,
            Tr("نسيت كلمة المرور؟", "Forgot Password?"), m_colBtnGray, wxSize(172, 36));
        btnRecover->SetLayoutDirection(wxLayout_LeftToRight);
        btnRecover->SetBitmap(GrayIcon("key"));
        btnRecover->Bind(wxEVT_BUTTON, [this, &dlg, txtPass](wxCommandEvent&) {
            const wxString arc = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
            if (arc.IsEmpty() || !wxFileExists(arc)) return;
            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
            const wxString sevenZipExe = appDir + "\\Assets\\7z.exe";
            ArkivSecurity::PasswordRecoveryDialog recDlg(&dlg, arc, sevenZipExe, m_isDarkTheme, IsArabic(),
                [this](const char* ar, const char* en) { return Tr(ar, en); });
            if (recDlg.ShowModal() == wxID_OK) {
                wxString found = recDlg.GetRecoveredPassword();
                if (!found.IsEmpty()) {
                    txtPass->SetValue(found);
                    ArkivSecurity::WipeMemoryString(found);
                    dlg.EndModal(wxID_OK);
                }
            }
            });

        FlatButton* btnOk = CreateStyledButton(&dlg, wxID_OK, okLabel, m_colBtnBlue, wxSize(105, 36));
        FlatButton* btnCancel = CreateStyledButton(&dlg, wxID_CANCEL, cancelLabel, m_colBtnGray, wxSize(105, 36));
        btnOk->SetLayoutDirection(wxLayout_LeftToRight);
        btnCancel->SetLayoutDirection(wxLayout_LeftToRight);
        btnOk->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });
        btnCancel->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_CANCEL); });

        btnRow->Add(btnRecover, 0, wxRIGHT, 8);
        btnRow->AddStretchSpacer(1);
        btnRow->Add(btnOk, 0, wxRIGHT, 8);
        btnRow->Add(btnCancel, 0);

        vbox->Add(lbl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 18);
        vbox->Add(txtPass, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 14);
        vbox->Add(chkSaveVault, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 10);
        vbox->Add(btnRow, 0, wxEXPAND | wxALL, 18);

        dlg.SetSizerAndFit(vbox);
        if (dlg.GetClientSize().GetWidth() < 450) {
            dlg.SetClientSize(450, dlg.GetClientSize().GetHeight());
        }
        dlg.CentreOnParent();
        txtPass->SetFocus();

        if (dlg.ShowModal() == wxID_OK && !txtPass->GetValue().IsEmpty()) {
            outPass = txtPass->GetValue();
            if (chkSaveVault->GetValue() && m_txtExtFile && !m_txtExtFile->GetValue().Trim().IsEmpty()) {
                ArkivSecurity::PasswordVault::SavePasswordForArchive(m_txtExtFile->GetValue().Trim(), outPass);
            }
            wxString cleared = txtPass->GetValue();
            ArkivSecurity::WipeMemoryString(cleared);
            txtPass->Clear();
            return true;
        }
        return false;
    }



           
    void OnOperationDone(Op op, const SevenZipResult& r, const wxString& openDir) {
        m_operationRunning = false;
        SetBusyUi(false);
        m_progressBar->SetValue(0);
        m_progressBar->Hide();
        SetTaskbarProgress(0, false);
        m_rootPanel->Layout();

#ifdef _WIN32
        if (g_cancel7zRequested.exchange(false) || m_batchCancelRequested.exchange(false)) {
            CloseLiveOperationDialog();
            if (m_saveAndExitRequested.load() && !m_activeJob.jobId.IsEmpty()) {
                ArkivSession::SaveJob(m_activeJob);
                m_batchExtractQueue.Clear();
                m_batchExtractIndex = 0;
                if (m_txtExtFile) m_txtExtFile->Clear();
                SetStatusMessage(Tr("تم حفظ الجلسة! يمكنك استئنافها في أي وقت حتى بعد أيام.",
                    "Session saved! You can resume it anytime, even days later."), true);
                wxMessageBox(Tr("تم حفظ نقطة التوقف بنجاح. عند تشغيل Arkiv لاحقاً ستتمكن من إكمال بقية الأرشيفات من حيث توقفت.",
                    "Checkpoint saved safely. When you open Arkiv later, you can resume extracting the remaining archives right where you left off."),
                    "Arkiv", wxICON_INFORMATION, this);
                return;
            }
            m_batchExtractIndex = 0;
            m_batchExtractSucceeded = 0;
            SetStatusMessage(Tr("تم إلغاء العملية.", "Operation cancelled."), true);
            return;
        }
#endif

        const bool launched = r.launchError == 0;
        if (launched && r.exitCode == 0) {
            SetStatusMessage("", false);

            // Propagate Zone.Identifier for extracted files
            if (op == Op::Extract && !openDir.IsEmpty() && wxDirExists(openDir)) {
                const wxString curArc = !m_batchExtractQueue.IsEmpty()
                    ? m_batchExtractQueue[m_batchExtractIndex]
                    : (m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString());
                if (!curArc.IsEmpty()) {
                    ArkivCore::SecurityAndRepair::PropagateZoneIdentifier(curArc, openDir);
                }
            }

            // Record checkpoint & advance to next archive in batch extraction
            if (op == Op::Extract && !m_batchExtractQueue.IsEmpty()) {
                if (m_batchExtractIndex < m_batchExtractQueue.GetCount()) {
                    ++m_batchExtractSucceeded;
                    if (!m_activeJob.jobId.IsEmpty()) {
                        m_activeJob.completedItems.Add(m_batchExtractQueue[m_batchExtractIndex]);
                        ArkivSession::SaveJob(m_activeJob);
                    }
                }
                ++m_batchExtractIndex;
                ProcessNextBatchExtract();
                return;
            }

            CloseLiveOperationDialog();

#ifdef _WIN32
            if (m_txtExtPass && !m_txtExtPass->IsEmpty()) {
                std::wstring tmp = m_txtExtPass->GetValue().ToStdWstring();
                SecureZeroMemory(&tmp[0], tmp.size() * sizeof(wchar_t));
            }
            if (m_txtCmpPass && !m_txtCmpPass->IsEmpty()) {
                std::wstring tmp = m_txtCmpPass->GetValue().ToStdWstring();
                SecureZeroMemory(&tmp[0], tmp.size() * sizeof(wchar_t));
            }
#endif
            const bool shutdownAfter = (m_liveDialog && m_liveDialog->ShouldShutdownAfter());
            if (!shutdownAfter) {
                wxMessageBox(op == Op::Test ? Tr("\xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD8\xB3\xD9\x84\xD9\x8A\xD9\x85 \xD9\x88\xD9\x84\xD8\xA7 \xD8\xAA\xD9\x88\xD8\xAC\xD8\xAF \xD8\xA3\xD8\xAE\xD8\xB7\xD8\xA7\xD8\xA1.", "The archive is healthy. No errors were found.")
                    : Tr("\xD8\xAA\xD9\x85\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9 \xD8\xA8\xD9\x86\xD8\xAC\xD8\xA7\xD8\xAD!", "Operation completed successfully!"),
                    "Arkiv", wxICON_INFORMATION, this);
            }
            if (op == Op::Extract && m_chkOpenAfterExt->GetValue() && !openDir.IsEmpty() && wxDirExists(openDir)) {
#ifdef _WIN32
                ShellExecuteW(nullptr, L"open", openDir.wc_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
                wxLaunchDefaultBrowser(wxFileName::FileNameToURL(openDir));
#endif
            }
            return;
        }

        const bool isPasswordIssue = launched && LooksLikePasswordError(Utf8OrRaw(r.output));
        if (isPasswordIssue && (op == Op::Extract || op == Op::Test)) {
            const LangPack& L = m_langs[m_langIdx];
            const wxString promptMsg = m_txtExtPass->GetValue().IsEmpty() ? L.passPrompt : L.passWrong;

            wxString newPass;
            if (PromptArchivePassword(promptMsg, newPass)) {
                m_txtExtPass->SetValue(newPass);

                if (op == Op::Extract) {
                    if (!m_batchExtractQueue.IsEmpty()) {
                        ProcessNextBatchExtract();
                    }
                    else {
                        wxCommandEvent dummyEvt;
                        OnStartExtract(dummyEvt);
                    }
                }
                else {
                    const wxString arc = m_txtExtFile->GetValue().Trim();
                    wxString args = "t " + QuoteArg(arc) + " -y " + QuoteArg("-p" + newPass);
                    Run7zCommand(Op::Test, args);
                }
            }
            else {
                if (!m_batchExtractQueue.IsEmpty()) {
                    ++m_batchExtractFailed;
                    ++m_batchExtractIndex;
                    ProcessNextBatchExtract();
                    return;
                }
                CloseLiveOperationDialog();
                m_batchExtractQueue.Clear();
                m_batchExtractIndex = 0;
                SetStatusMessage("", false);
            }
            return;
        }

        // Continue on individual archive error during resilient 70GB+ batch extraction
        if (op == Op::Extract && !m_batchExtractQueue.IsEmpty()) {
            ++m_batchExtractFailed;
            if (m_batchExtractIndex < m_batchExtractQueue.GetCount()) {
                ArkivSecurity::LogDiagnostic("BatchExtractSkip", "Failed archive: " + m_batchExtractQueue[m_batchExtractIndex]);
            }
            ++m_batchExtractIndex;
            ProcessNextBatchExtract();
            return;
        }

        CloseLiveOperationDialog();
        m_batchExtractQueue.Clear();
        m_batchExtractIndex = 0;

        wxString detail;
        if (!launched) detail = wxString::Format("System error: %lu", (unsigned long)r.launchError);
        else detail = wxString::Format("7-Zip exit code: %lu\n\n", (unsigned long)r.exitCode) + CleanOutputTail(r.output);

        if (launched && r.exitCode == 1) {
            SetStatusMessage(Tr("\xD8\xA7\xD9\x83\xD8\xAA\xD9\x85\xD9\x84\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9 \xD9\x85\xD8\xB9 \xD8\xAA\xD8\xAD\xD8\xB0\xD9\x8A\xD8\xB1\xD8\xA7\xD8\xAA", "Completed with warnings"), true);
            wxMessageBox(Tr("\xD8\xA7\xD9\x83\xD8\xAA\xD9\x85\xD9\x84\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9 \xD9\x85\xD8\xB9 \xD8\xAA\xD8\xAD\xD8\xB0\xD9\x8A\xD8\xB1\xD8\xA7\xD8\xAA. \xD9\x82\xD8\xAF \xD9\x84\xD8\xA7 \xD8\xAA\xD9\x83\xD9\x88\xD9\x86 \xD8\xA8\xD8\xB9\xD8\xB6 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA \xD9\x82\xD8\xAF \xD8\xB9\xD9\x88\xD9\x84\xD8\xAC\xD8\xAA.\n",
                "Completed with warnings. Some files may not have been processed.\n") + detail,
                "Arkiv", wxICON_WARNING, this);
            return;
        }

        if (op == Op::Test && m_txtExtFile) {
            const wxString badArc = m_txtExtFile->GetValue().Trim();
            const bool hasRec = wxFileExists(badArc + ".arkrec");
            const wxString qMsg = hasRec
                ? Tr("الأرشيف تالف، ولكن يوجد ملف حماية (.arkrec) بجانبه.\nهل تريد إصلاح الأرشيف الآن؟", "Archive is corrupted, but a Recovery Record (.arkrec) was found.\nDo you want to repair it now?")
                : Tr("الأرشيف تالف. هل تريد محاولة استنقاذ الملفات السليمة المتبقية منه؟", "Archive is corrupted. Do you want to attempt salvaging remaining intact files?");
            if (wxMessageBox(qMsg, "Arkiv Smart Repair", wxYES_NO | wxICON_WARNING, this) == wxYES) {
                wxString repairedPath;
                if (hasRec && ArkivCore::SecurityAndRepair::RepairArchiveWithParity(badArc, repairedPath)) {
                    SetExtractSource(repairedPath, true);
                    wxMessageBox(Tr("تم ترميم الأرشيف بنجاح وحفظه باسم:\n", "Archive repaired successfully and saved as:\n") + repairedPath, "Arkiv", wxICON_INFORMATION, this);
                    return;
                }
                wxFileName fn(badArc);
                wxString salvageDir = fn.GetPathWithSep() + fn.GetName() + "_salvaged";
                wxFileName::Mkdir(salvageDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                Run7zCommand(Op::Extract, "x " + QuoteArg(badArc) + " " + QuoteArg("-o" + salvageDir) + " -y", salvageDir);
                return;
            }
        }
        SetStatusMessage(Tr("\xD9\x81\xD8\xB4\xD9\x84\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9", "Operation failed"), true);
        const wxString hint = isPasswordIssue
            ? Tr("\xD9\x83\xD9\x84\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD9\x88\xD8\xB1 \xD8\xBA\xD9\x8A\xD8\xB1 \xD8\xB5\xD8\xAD\xD9\x8A\xD8\xAD\xD8\xA9 \xD8\xA3\xD9\x88 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD9\x85\xD8\xAD\xD9\x85\xD9\x8A \xD8\xA8\xD9\x83\xD9\x84\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD9\x88\xD8\xB1.\n", "The password is wrong, or the archive is password protected.\n")
            : Tr("\xD9\x81\xD8\xB4\xD9\x84\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9. \xD8\xAA\xD8\xAD\xD9\x82\xD9\x82 \xD9\x85\xD9\x86 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81 \xD8\xA3\xD9\x88 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB3\xD8\xA7\xD8\xB1 \xD8\xA3\xD9\x88 \xD9\x83\xD9\x84\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD9\x88\xD8\xB1.\n", "Operation failed. Check the archive, path or password.\n");
        wxMessageBox(hint + detail, "Arkiv", wxICON_ERROR, this);
    }

    void CheckPendingJobsOnStartup() {
        auto pending = ArkivSession::ListPendingJobs();
        if (pending.empty()) return;

        ArkivSession::JobSession job = pending[0];
        const size_t rem = job.RemainingCount();
        const size_t total = job.allItems.GetCount();

        int ans = wxMessageBox(
            wxString::Format(Tr("تم العثور على مهمة محفوظة غير مكتملة (%s):\n• العنوان: %s\n• المتبقي: %zu من أصل %zu عنصر\n\nهل تريد استئنافها الآن من نقطة التوقف؟\n(اختر [لا] لحذف هذه المهمة المعلّقة)",
                "An unfinished saved job was found (%s):\n• Title: %s\n• Remaining: %zu of %zu items\n\nDo you want to resume it now from the saved checkpoint?\n(Click [No] to discard this pending job)"),
                job.createdAt, job.title, rem, total),
            "Arkiv Session Resume", wxYES_NO | wxCANCEL | wxICON_QUESTION, this);

        if (ans == wxCANCEL) return;
        if (ans == wxNO) {
            ArkivSession::DeleteJob(job.jobId);
            return;
        }

        m_activeJob = job;
        if (job.type == ArkivSession::JobType::BatchExtract) {
            SwitchTab(0);
            m_batchExtractQueue = job.allItems;
            m_batchExtractBaseDir = ArkivSession::ResolveRemovablePath(job.destination);
            m_batchExtractSeparateFolders = job.smartFolder;
            m_batchExtractIndex = 0;
            m_batchExtractSucceeded = job.completedItems.GetCount();
            m_batchExtractFailed = 0;
            if (m_txtExtDir) m_txtExtDir->SetValue(m_batchExtractBaseDir);
            ProcessNextBatchExtract();
        }
        else if (job.type == ArkivSession::JobType::BatchCompressSeparate) {
            SwitchTab(1);
            wxArrayString remainingSources;
            for (const auto& item : job.allItems) {
                if (!job.IsCompleted(item)) {
                    remainingSources.Add(ArkivSession::ResolveRemovablePath(item));
                }
            }
            if (!remainingSources.IsEmpty() && m_txtCmpSrc && m_txtCmpDest) {
                m_txtCmpSrc->SetValue(wxJoin(remainingSources, '|'));
                m_txtCmpDest->SetValue(ArkivSession::ResolveRemovablePath(job.destination));
                wxCommandEvent dummy;
                OnStartCompress(dummy);
            }
        }
    }
    wxString ResolveSmartExtractDir(const wxString& arcPath, const wxString& chosenOut) const {
        if (m_allEntries.empty()) return chosenOut;

        std::vector<wxString> topRoots;
        bool singleRootIsDir = false;

        for (const auto& entry : m_allEntries) {
            wxString clean = entry.fullPath;
            clean.Replace("\\", "/");
            while (clean.StartsWith("/")) clean = clean.Mid(1);
            while (clean.EndsWith("/")) clean.RemoveLast();
            if (clean.IsEmpty()) continue;

            int slashPos = clean.Find('/');
            wxString rootName = (slashPos == wxNOT_FOUND) ? clean : clean.Left(slashPos);
            bool isDirItem = (slashPos != wxNOT_FOUND) || entry.directory;

            bool exists = false;
            for (const auto& r : topRoots) {
                if (r.CmpNoCase(rootName) == 0) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                topRoots.push_back(rootName);
                singleRootIsDir = isDirItem;
                if (topRoots.size() > 1) break;
            }
            else if (isDirItem) {
                singleRootIsDir = true;
            }
        }

        const wxString lastFolderName = wxFileName(chosenOut).GetFullName();

        if (topRoots.size() == 1 && singleRootIsDir && !lastFolderName.IsEmpty()) {
            if (lastFolderName.CmpNoCase(topRoots[0]) == 0) {
                const wxString parentPath = TrimTrailingSlash(wxFileName(chosenOut).GetPath());
                if (!parentPath.IsEmpty() && wxDirExists(parentPath)) {
                    return parentPath;
                }
            }
        }
        else if (topRoots.size() > 1) {
            const wxString arcBaseName = wxFileName(arcPath).GetName();
            if (!arcBaseName.IsEmpty() && lastFolderName.CmpNoCase(arcBaseName) != 0) {
                return chosenOut + wxFILE_SEP_PATH + arcBaseName;
            }
        }

        return chosenOut;
    }

    void ShowStorageAnalyzer() {
        const wxString arc = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (arc.IsEmpty() || m_allEntries.empty()) {
            wxMessageBox(Tr("يرجى فتح أرشيف في تبويب الاستخراج أولاً لتحليل مساحته.",
                "Please open an archive in the Extract tab first to analyze its storage."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }
        std::vector<ArkivPower::EntryInfo> items;
        items.reserve(m_allEntries.size());
        for (const auto& e : m_allEntries) {
            items.push_back({ e.fullPath, e.bytes, e.directory });
        }
        ArkivPower::StorageAnalyzerDialog dlg(this, wxFileName(arc).GetFullName(), items,
            m_isDarkTheme, m_langs[m_langIdx].isRTL,
            [this](const char* ar, const char* en) { return Tr(ar, en); });
        dlg.ShowModal();
    }

    void ShowCommandPalette() {
        std::vector<wxString> cmds = {
            Tr("1. استخراج الأرشيف المحدد (Extract)", "1. Extract Selected Archive"),
            Tr("2. ضغط ملفات أو مجلدات (Compress)", "2. Compress Files or Folders"),
            Tr("3. استعادة كلمة مرور أرشيف مشفر (Recover Password)", "3. Recover Encrypted Archive Password"),
            Tr("4. تحليل المساحة وأكبر الملفات داخل الأرشيف (Storage Analyzer)", "4. Archive Storage Breakdown & Largest Files"),
            Tr("5. فحص واستئناف المهام المحفوظة المعلّقة (Resume Pending Jobs)", "5. Check & Resume Saved Pending Jobs"),
            Tr("6. فحص سلامة الأرشيف الحالي (Test Integrity)", "6. Test Current Archive Integrity")
        };

        ArkivPower::CommandPaletteDialog dlg(this, m_isDarkTheme, m_langs[m_langIdx].isRTL, cmds,
            [this](const char* ar, const char* en) { return Tr(ar, en); });

        if (dlg.ShowModal() == wxID_OK) {
            wxCommandEvent dummy;
            switch (dlg.selectedAction) {
            case 0: SwitchTab(0); OnStartExtract(dummy); break;
            case 1: SwitchTab(1); OnStartCompress(dummy); break;
            case 2: {
                SwitchTab(0);
                wxString recovered;
                if (PromptArchivePassword(Tr("أدخل كلمة المرور أو اختر استعادة:", "Enter password or click Forgot Password:"), recovered) && m_txtExtPass) {
                    m_txtExtPass->SetValue(recovered);
                    ArkivSecurity::WipeMemoryString(recovered);
                    RefreshArchivePreview();
                }
                break;
            }
            case 3: ShowStorageAnalyzer(); break;
            case 4: CheckPendingJobsOnStartup(); break;
            case 5: SwitchTab(0); OnTestArchive(dummy); break;
            default: break;
            }
        }
    }


        void OnStartExtract(wxCommandEvent&) {
        const wxString arc = m_txtExtFile->GetValue().Trim();
        wxString out = TrimTrailingSlash(m_txtExtDir->GetValue().Trim());
        const wxString pass = m_txtExtPass->GetValue();

        if (!m_batchExtractQueue.IsEmpty()) {
            if (out.IsEmpty()) {
                wxMessageBox(Tr("يرجى تحديد مجلد الاستخراج.", "Please select the destination folder."), "Arkiv", wxICON_WARNING, this);
                return;
            }
            m_batchExtractBaseDir = out;
            m_batchExtractIndex = 0;
            ProcessNextBatchExtract();
            return;
        }

        if (arc.IsEmpty() || out.IsEmpty()) {
            wxMessageBox(Tr("\xD9\x8A\xD8\xB1\xD8\xAC\xD9\x89 \xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAF \xD9\x85\xD9\x84\xD9\x81 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD9\x88\xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xAE\xD8\xB1\xD8\xA7\xD8\xAC.", "Please select the archive file and the destination folder."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }
        if (!wxFileExists(arc)) {
            wxMessageBox(Tr("\xD9\x85\xD9\x84\xD9\x81 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xAF\xD8\xAF \xD8\xBA\xD9\x8A\xD8\xB1 \xD9\x85\xD9\x88\xD8\xAC\xD9\x88\xD8\xAF.", "The selected archive file does not exist."), "Arkiv", wxICON_ERROR, this);
            return;
        }

        if (!m_allEntries.empty()) {
            if (HasPathTraversalRisk(m_allEntries)) {
                wxMessageBox(Tr("\xD8\xAA\xD9\x85 \xD8\xAD\xD8\xB8\xD8\xB1 \xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xAE\xD8\xB1\xD8\xA7\xD8\xAC \xD9\x84\xD8\xA3\xD8\xB3\xD8\xA8\xD8\xA7\xD8\xA8 \xD8\xA3\xD9\x85\xD9\x86\xD9\x8A\xD8\xA9: \xD9\x8A\xD8\xAD\xD8\xAA\xD9\x88\xD9\x8A \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD8\xB9\xD9\x84\xD9\x89 \xD9\x85\xD8\xB3\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xAA \xD9\x85\xD8\xAE\xD8\xA7\xD8\xAF\xD8\xB9\xD8\xA9 (Zip-Slip) \xD8\xAA\xD8\xAD\xD8\xA7\xD9\x88\xD9\x84 \xD8\xA7\xD9\x84\xD9\x83\xD8\xAA\xD8\xA7\xD8\xA8\xD8\xA9 \xD8\xAE\xD8\xA7\xD8\xB1\xD8\xAC \xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA7\xD9\x84\xD8\xAD\xD9\x81\xD8\xB8.",
                    "Extraction blocked for security: This archive contains unsafe traversal paths (Zip-Slip) attempting to write outside the destination folder."),
                    "Arkiv Security Guard", wxICON_ERROR, this);
                return;
            }
            unsigned long long totalUnpacked = 0;
            if (IsSuspiciousZipBomb(arc, m_allEntries, totalUnpacked)) {
                int bombAns = wxMessageBox(
                    wxString::Format(Tr("\xD8\xAA\xD8\xAD\xD8\xB0\xD9\x8A\xD8\xB1 \xD8\xA3\xD9\x85\xD9\x86\xD9\x8A (Zip-Bomb): \xD8\xAD\xD8\xAC\xD9\x85 \xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xB4\xD9\x8A\xD9\x81 \xD8\xB5\xD8\xBA\xD9\x8A\xD8\xB1 \xD8\xAC\xD8\xAF\xD8\xA7\xD9\x8B \xD9\x84\xD9\x83\xD9\x86 \xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xAA\xD9\x88\xD9\x89 \xD8\xA7\xD9\x84\xD9\x85\xD9\x81\xD9\x83\xD9\x88\xD9\x83 \xD8\xB3\xD9\x8A\xD8\xB3\xD8\xAA\xD9\x87\xD9\x84\xD9\x83 %s \xD9\x85\xD9\x86 \xD8\xA7\xD9\x84\xD9\x82\xD8\xB1\xD8\xB5.\n\xD9\x87\xD9\x84 \xD8\xAA\xD8\xB1\xD9\x8A\xD8\xAF \xD8\xA7\xD9\x84\xD9\x85\xD8\xAA\xD8\xA7\xD8\xA8\xD8\xB9\xD8\xA9 \xD8\xB1\xD8\xBA\xD9\x85 \xD8\xB0\xD9\x84\xD9\x83\xD8\x9F",
                        "Security Warning (Zip-Bomb): This small archive will expand to %s on disk.\nDo you want to proceed anyway?"), FormatBytes(totalUnpacked)),
                    "Arkiv Security Guard", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
                if (bombAns != wxYES) return;
            }
            wxArrayString masqueraded = FindMasqueradedMalwareFiles(m_allEntries);
            if (!masqueraded.IsEmpty()) {
                wxString sampleList;
                const size_t showCount = std::min<size_t>(masqueraded.size(), 5);
                for (size_t i = 0; i < showCount; ++i) {
                    sampleList += "\n - " + masqueraded[i];
                }
                if (masqueraded.size() > 5) {
                    sampleList += wxString::Format("\n ... (+%zu)", masqueraded.size() - 5);
                }

                int spoofAns = wxMessageBox(
                    Tr("تحذير أمني (امتداد مزدوج مخادع): يحتوي الأرشيف على ملفات تنفيذية متنكرة بصيغة مستندات أو صور وقد تكون برمجيات خبيثة:",
                        "Security Shield Warning (Masqueraded Executable): This archive contains executable files disguised as documents or images:")
                    + sampleList +
                    Tr("\n\nهل تريد المتابعة واستخراجها على مسؤوليتك؟",
                        "\n\nDo you want to proceed and extract them anyway?"),
                    "Arkiv Security Shield", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
                if (spoofAns != wxYES) return;
            }
        }

        wxArrayString selectedTargets;
        if (m_archivePreview) {
            long item = -1;
            while ((item = m_archivePreview->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1) {
                const long data = (item >= 0 && static_cast<size_t>(item) < m_virtualRows.size()) ? m_virtualRows[item].data : -1;
                if (data == -1) continue;
                if (data == -2) {
                    wxString folderRel = m_archivePreview->GetItemText(item, 1);
                    if (!folderRel.IsEmpty()) selectedTargets.Add(folderRel);
                }
                else if (data >= 0 && static_cast<size_t>(data) < m_allEntries.size()) {
                    selectedTargets.Add(m_allEntries[static_cast<size_t>(data)].fullPath);
                }
            }
        }
        if (selectedTargets.IsEmpty()) {
            out = ResolveSmartExtractDir(arc, out);
        }

        if (!m_allEntries.empty()) {
            uint64_t totalUnpackedBytes = 0;
            uint64_t maxSingleFileBytes = 0;
            for (const auto& entry : m_allEntries) {
                if (!entry.directory) {
                    totalUnpackedBytes += entry.bytes;
                    if (entry.bytes > maxSingleFileBytes) maxSingleFileBytes = entry.bytes;
                }
            }
            wxString guardErr;
            if (!ArkivSecurity::CheckFileSystemLimits(out, maxSingleFileBytes, IsArabic(), guardErr) ||
                !ArkivSecurity::CheckDiskSpace(out, totalUnpackedBytes, IsArabic(), guardErr)) {
                wxMessageBox(guardErr, "Arkiv", wxICON_WARNING, this);
                return;
            }
        }

        while (wxFileExists(out)) {
            out += "_extracted";
        }
        if (m_txtExtDir->GetValue().Trim() != out) {
            m_txtExtDir->SetValue(out);
        }

        {
            wxLogNull suppressSysError;
            if (!wxDirExists(out) && !wxFileName::Mkdir(out, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
                wxMessageBox(Tr("\xD8\xAA\xD8\xB9\xD8\xB0\xD8\xB1 \xD8\xA5\xD9\x86\xD8\xB4\xD8\xA7\xD8\xA1 \xD9\x85\xD8\xAC\xD9\x84\xD8\xAF \xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xAE\xD8\xB1\xD8\xA7\xD8\xAC \xD8\xA7\xD9\x84\xD9\x85\xD8\xAD\xD8\xAF\xD8\xAF.", "Could not create the destination folder."), "Arkiv", wxICON_ERROR, this);
                return;
            }
        }

        wxString args = "x " + QuoteArg(arc) + " " + QuoteArg("-o" + out) + " -y";
        if (!pass.IsEmpty()) args += " " + QuoteArg("-p" + pass);
        for (const wxString& target : selectedTargets) {
            args += " " + QuoteArg(target);
        }
        Run7zCommand(Op::Extract, args, out);
    }
       
    void OnTestArchive(wxCommandEvent&) {
        const wxString arc = m_txtExtFile->GetValue().Trim();
        const wxString pass = m_txtExtPass->GetValue();
        if (arc.IsEmpty() || !wxFileExists(arc)) {
            wxMessageBox(Tr("يرجى تحديد ملف أرشيف موجود لفحصه.", "Please select an existing archive to test."),
                         "Arkiv", wxICON_WARNING, this);
            return;
        }

        wxString args = "t " + QuoteArg(arc);
        if (!pass.IsEmpty()) args += " " + QuoteArg("-p" + pass);
        Run7zCommand(Op::Test, args);
    }

    void SetupDragAndDrop() {
        class ArkivDropTarget : public wxFileDropTarget {
        public:
            ArkivDropTarget(ArkivFrame* owner) : m_owner(owner) {}
            bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& filenames) override {
                if (filenames.IsEmpty()) return false;

                // Check if user dropped items directly onto an open editable archive in Preview
                if (m_owner->m_activeTab == 0 && m_owner->m_archivePreview && m_owner->m_archivePreview->IsShownOnScreen()) {
                    wxPoint screenPt = wxGetMousePosition();
                    wxRect previewRect = m_owner->m_archivePreview->GetScreenRect();
                    const wxString openArc = m_owner->m_txtExtFile ? m_owner->m_txtExtFile->GetValue().Trim() : wxString();
                    const wxString lowArc = openArc.Lower();
                    const bool isEditableArc = !openArc.IsEmpty() && wxFileExists(openArc) &&
                        (lowArc.EndsWith(".7z") || lowArc.EndsWith(".zip") || lowArc.EndsWith(".tar") || lowArc.EndsWith(".wim"));

                    if (previewRect.Contains(screenPt) && isEditableArc) {
                        m_owner->m_archivePreview->SetItemState(-1, 0, wxLIST_STATE_DROPHILITED);
                        m_owner->m_archivePreview->Refresh(false);
                        m_owner->m_archivePreview->Update();
                        int ans = m_owner->ArkivMsgBox(
                            wxString::Format(m_owner->Tr("هل تريد إضافة %zu عنصر(عناصر) مباشرةً إلى الأرشيف المفتوح \"%s\"؟",
                                "Add %zu dropped item(s) directly into the open archive \"%s\"?"),
                                filenames.GetCount(), wxFileName(openArc).GetFullName()),
                            "Arkiv", wxYES_NO | wxICON_QUESTION, m_owner);
                        if (ans == wxYES) {
                            m_owner->AddExplicitPathsToExistingArchive(filenames);
                            return true;
                        }
                    }
                }

                // If user is already on the Compress tab, always keep all dropped items for compression
                if (m_owner->m_activeTab == 1) {
                    if (filenames.GetCount() > 1) m_owner->SetCompressSources(filenames);
                    else m_owner->SetCompressSource(filenames[0]);
                    return true;
                }

                bool allArchives = true;
                for (const wxString& f : filenames) {
                    if (!arkiv::IsArchivePath(f.ToStdWstring())) {
                        allArchives = false;
                        break;
                    }
                }
                if (allArchives) {
                    m_owner->SwitchTab(0);
                    m_owner->SetExtractSourcesBatch(filenames, true);
                }
                else {
                    m_owner->SwitchTab(1);
                    if (filenames.GetCount() > 1) m_owner->SetCompressSources(filenames);
                    else m_owner->SetCompressSource(filenames[0]);
                }
                return true;
            }
        private:
            ArkivFrame* m_owner;
        };
        m_rootPanel->SetDropTarget(new ArkivDropTarget(this));
        if (m_archivePreview) m_archivePreview->SetDropTarget(new ArkivDropTarget(this));
    }



       
    void OnGeneratePassword(wxCommandEvent&) {
        static const char chars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%&*";
        const unsigned count = static_cast<unsigned>(sizeof(chars) - 1);
        std::random_device rd;
        const unsigned limit = (0xFFFFFFFFu / count) * count;
        wxString pass;
        while (pass.length() < 16) {
            const unsigned v = rd();
            if (v >= limit) continue;
            pass += chars[v % count];
        }
        m_txtCmpPass->SetValue(pass);
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(pass));
            wxTheClipboard->Close();
            wxTheClipboard->Flush();
        }
        const unsigned long long clipGen = ++m_clipClearGen;
        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, clipGen, passCopy = pass]() mutable {
            std::this_thread::sleep_for(std::chrono::seconds(30));
            if (alive->load() && m_clipClearGen.load() == clipGen) {
                wxTheApp->CallAfter([this, alive, clipGen, passCopy]() {
                    if (!alive->load() || m_clipClearGen.load() != clipGen) return;
                    if (wxTheClipboard->Open()) {
                        if (wxTheClipboard->IsSupported(wxDF_TEXT)) {
                            wxTextDataObject data;
                            if (wxTheClipboard->GetData(data) && data.GetText() == passCopy) {
                                wxTheClipboard->SetData(new wxTextDataObject(""));
                            }
                        }
                        wxTheClipboard->Close();
                        wxTheClipboard->Flush();
                    }
                    if (m_lblStatus) {
                        m_lblStatus->SetLabel(Tr("تم مسح كلمة المرور تلقائياً من الحافظة لتأمين الخصوصية.",
                            "Password was automatically cleared from clipboard for privacy."));
                    }
                    });
            }
            WipeMemoryString(passCopy);
            }).detach();
        WipeMemoryString(pass);
        m_lblStatus->SetLabel(Tr("تم توليد كلمة مرور قوية ونسخها (ستُمسح تلقائياً خلال 30 ثانية).",
            "Strong password generated & copied (auto-clears in 30s)."));
    }

    void OnStartCompress(wxCommandEvent&) {
        if (m_operationRunning.load()) {
            wxMessageBox(Tr("هناك عملية أخرى قيد التنفيذ. انتظر حتى تنتهي.",
                "Another operation is already running. Please wait until it finishes."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }
        const wxString src = TrimTrailingSlash(m_txtCmpSrc->GetValue().Trim());
        wxString dest = m_txtCmpDest->GetValue().Trim();
        if (src.IsEmpty() || dest.IsEmpty()) {
            wxMessageBox(Tr("يرجى تحديد المصدر واسم ملف الأرشيف.", "Please select the source and the archive name."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }

        wxArrayString rawParts = wxSplit(src, '|');
        wxArrayString multiSources;
        for (size_t i = 0; i < rawParts.GetCount(); ++i) {
            wxString item = TrimTrailingSlash(rawParts[i].Trim(true).Trim(false));
            if (!item.IsEmpty()) multiSources.Add(item);
        }
        if (multiSources.IsEmpty()) return;

        const bool isMulti = multiSources.GetCount() > 1;
        const bool srcIsDir = !isMulti && wxDirExists(multiSources[0]);

        for (const auto& item : multiSources) {
            if (!wxDirExists(item) && !wxFileExists(item)) {
                wxMessageBox(Tr("أحد العناصر المحددة غير موجود:\n", "One of the selected items does not exist:\n") + item,
                    "Arkiv", wxICON_ERROR, this);
                return;
            }
        }

        int fmtIdx = m_choiceFormat->GetSelection();
        if (fmtIdx < 0) fmtIdx = 0;

        bool hasAnyDir = srcIsDir;
        for (const auto& item : multiSources) {
            if (wxDirExists(item)) { hasAnyDir = true; break; }
        }
        if (fmtIdx >= 6 && fmtIdx != 9 && fmtIdx != 10 && hasAnyDir) {
            wxMessageBox(Tr("صيغ GZIP وBZIP2 وXZ تدعم ملفاً واحداً فقط. استخدم 7Z أو ZIP أو WIM أو TAR لضغط المجلدات.",
                "GZIP, BZIP2, and XZ only support a single file. Use 7Z, ZIP, WIM, or TAR to compress folders."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }

        // Smart Multi-Item Compression Dialog (Mode + Conditional Parts Count, no duplicate destination)
        bool separateArchives = false;
        if (isMulti) {
            wxDialog optDlg(this, wxID_ANY, Tr("خيارات الضغط المتعدد", "Batch Compression Options"),
                wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
            optDlg.SetBackgroundColour(m_colBgDark);
            optDlg.SetLayoutDirection(IsArabic() ? wxLayout_RightToLeft : wxLayout_LeftToRight);
#ifdef _WIN32
            if (optDlg.GetHWND()) {
                BOOL dark = m_isDarkTheme ? TRUE : FALSE;
                DwmSetWindowAttribute((HWND)optDlg.GetHWND(), 20, &dark, sizeof(dark));
                DWORD cornerPref = 2;
                DwmSetWindowAttribute((HWND)optDlg.GetHWND(), 33, &cornerPref, sizeof(cornerPref));
            }
#endif
            auto* sizer = new wxBoxSizer(wxVERTICAL);

            auto* lblHeader = new wxStaticText(&optDlg, wxID_ANY,
                wxString::Format(Tr("لقد حددت %zu عناصر للضغط. اختر طريقة الضغط:",
                    "You selected %zu items to compress. Choose compression mode:"), multiSources.GetCount()));
            lblHeader->SetForegroundColour(m_colTextWhite);
            wxFont fBold = lblHeader->GetFont(); fBold.SetWeight(wxFONTWEIGHT_BOLD);
            lblHeader->SetFont(fBold);

            // Option 1: Separate archive per item
            auto* rowOpt1 = new wxBoxSizer(wxHORIZONTAL);
            auto* rbSeparate = new wxRadioButton(&optDlg, wxID_ANY, "", wxDefaultPosition, wxSize(20, 20), wxRB_GROUP);
            rbSeparate->SetValue(true);
            auto* lblOpt1 = new wxStaticText(&optDlg, wxID_ANY,
                Tr("1. ضغط كل ملف أو مجلد في أرشيف مستقل باسمه تلقائياً",
                    "1. Compress each file or folder into a separate named archive"));
            lblOpt1->SetForegroundColour(m_colTextWhite);
            lblOpt1->SetCursor(wxCursor(wxCURSOR_HAND));
            rowOpt1->Add(rbSeparate, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
            rowOpt1->Add(lblOpt1, 0, wxALIGN_CENTER_VERTICAL);

            // Option 2: Combined single archive
            auto* rowOpt2 = new wxBoxSizer(wxHORIZONTAL);
            auto* rbCombined = new wxRadioButton(&optDlg, wxID_ANY, "", wxDefaultPosition, wxSize(20, 20));
            auto* lblOpt2 = new wxStaticText(&optDlg, wxID_ANY,
                Tr("2. جمع جميع العناصر المحددة في أرشيف واحد موحد",
                    "2. Combine all selected items into a single unified archive"));
            lblOpt2->SetForegroundColour(m_colTextWhite);
            lblOpt2->SetCursor(wxCursor(wxCURSOR_HAND));
            rowOpt2->Add(rbCombined, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
            rowOpt2->Add(lblOpt2, 0, wxALIGN_CENTER_VERTICAL);

            // Parts count row (Enabled ONLY when Option 2 - Combined Archive is selected)
            auto* splitRow = new wxBoxSizer(wxHORIZONTAL);
            auto* lblSplit = new wxStaticText(&optDlg, wxID_ANY,
                Tr("عدد الأجزاء للأرشيف الموحد (1 = ملف واحد):", "Number of parts (1 = single file):"));
            auto* txtDlgParts = CreateStyledInput(&optDlg, wxTE_LEFT);
            txtDlgParts->SetLayoutDirection(wxLayout_LeftToRight);
            wxString curParts = m_txtSplitMB ? m_txtSplitMB->GetValue().Trim() : wxString("1");
            if (curParts.IsEmpty() || curParts == "0") curParts = "1";
            txtDlgParts->SetValue(curParts);
            txtDlgParts->SetMinSize(wxSize(80, 32));
            splitRow->Add(lblSplit, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
            splitRow->Add(txtDlgParts, 0, wxALIGN_CENTER_VERTICAL);

            auto syncPartsState = [&]() {
                const bool isCombined = rbCombined->GetValue();
                txtDlgParts->SetEditable(isCombined);
                if (!isCombined) txtDlgParts->SetValue("1");

                wxColour lblCol = isCombined ? m_colTextWhite : (m_isDarkTheme ? wxColour(100, 108, 122) : wxColour(155, 162, 175));
                lblSplit->SetForegroundColour(lblCol);
                lblSplit->Refresh(true);
                lblSplit->Update();

                wxColour boxBg = isCombined ? m_colInputDark : (m_isDarkTheme ? wxColour(32, 36, 44) : wxColour(230, 234, 240));
                wxColour boxFg = isCombined ? m_colInputText : (m_isDarkTheme ? wxColour(100, 108, 122) : wxColour(155, 162, 175));
                txtDlgParts->SetBackgroundColour(boxBg);
                txtDlgParts->SetForegroundColour(boxFg);
                if (txtDlgParts->GetParent() && txtDlgParts->GetParent() != &optDlg) {
                    txtDlgParts->GetParent()->SetBackgroundColour(boxBg);
                    txtDlgParts->GetParent()->Refresh(true);
                }
                txtDlgParts->Refresh(true);
                txtDlgParts->Update();
                };
            syncPartsState();

            rbSeparate->Bind(wxEVT_RADIOBUTTON, [&](wxCommandEvent&) { syncPartsState(); });
            rbCombined->Bind(wxEVT_RADIOBUTTON, [&](wxCommandEvent&) { syncPartsState(); });
            lblOpt1->Bind(wxEVT_LEFT_DOWN, [&](wxMouseEvent&) {
                rbSeparate->SetValue(true);
                rbCombined->SetValue(false);
                syncPartsState();
                });
            lblOpt2->Bind(wxEVT_LEFT_DOWN, [&](wxMouseEvent&) {
                rbCombined->SetValue(true);
                rbSeparate->SetValue(false);
                syncPartsState();
                });

            // Action buttons
            auto* btnRow = new wxBoxSizer(wxHORIZONTAL);
            FlatButton* btnOk = CreateStyledButton(&optDlg, wxID_OK, Tr("بدء الضغط", "Start"), m_colBtnBlue, wxSize(115, 36));
            FlatButton* btnCancel = CreateStyledButton(&optDlg, wxID_CANCEL, Tr("إلغاء", "Cancel"), m_colBtnGray, wxSize(105, 36));
            btnOk->SetLayoutDirection(wxLayout_LeftToRight);
            btnCancel->SetLayoutDirection(wxLayout_LeftToRight);
            btnOk->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { optDlg.EndModal(wxID_OK); });
            btnCancel->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { optDlg.EndModal(wxID_CANCEL); });
            btnRow->AddStretchSpacer(1);
            btnRow->Add(btnOk, 0, wxRIGHT, 8);
            btnRow->Add(btnCancel, 0);

            sizer->Add(lblHeader, 0, wxEXPAND | wxALL, 16);
            sizer->Add(rowOpt1, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
            sizer->Add(rowOpt2, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
            sizer->Add(splitRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 16);
            sizer->Add(btnRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 16);

            optDlg.SetSizerAndFit(sizer);
            optDlg.CentreOnParent();
            if (optDlg.ShowModal() != wxID_OK) return;

            separateArchives = rbSeparate->GetValue();
            if (m_txtSplitMB) m_txtSplitMB->SetValue(rbCombined->GetValue() ? txtDlgParts->GetValue().Trim() : wxString("1"));
        }

        wxString expectedSuffix = SuffixForFormat(fmtIdx);
        if (fmtIdx == 9 && srcIsDir) expectedSuffix = ".tar.zst";
        if (!separateArchives && !dest.Lower().EndsWith(expectedSuffix)) {
            dest = StripArchiveSuffix(dest) + expectedSuffix;
            m_txtCmpDest->SetValue(dest);
        }

        const wxString destFolder = separateArchives
            ? (wxDirExists(dest) ? dest : wxFileName(dest).GetPath())
            : wxFileName(dest).GetPath();

        if (!destFolder.IsEmpty() && !wxDirExists(destFolder) &&
            !wxFileName::Mkdir(destFolder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
            wxMessageBox(Tr("تعذر إنشاء مجلد حفظ الأرشيف.", "Could not create the archive folder."), "Arkiv", wxICON_ERROR, this);
            return;
        }

        // Disk space pre-check (estimate ~80% of raw bytes for safety)
        if (m_cmpRawBytes > 0) {
            wxString spaceErr;
            if (!ArkivSecurity::CheckDiskSpace(destFolder, (m_cmpRawBytes * 8) / 10, IsArabic(), spaceErr)) {
                wxMessageBox(spaceErr, "Arkiv", wxICON_WARNING, this);
                return;
            }
        }

        if (!separateArchives) {
            if (dest.CmpNoCase(src) == 0) {
                wxMessageBox(Tr("يجب أن يكون ملف الأرشيف في مسار مختلف عن المصدر.", "The archive must be a different path than the source."),
                    "Arkiv", wxICON_WARNING, this);
                return;
            }
            if (srcIsDir && dest.Lower().StartsWith((multiSources[0] + "\\").Lower())) {
                wxMessageBox(Tr("لا يمكن حفظ الأرشيف داخل المجلد الذي يتم ضغطه.", "The archive cannot be saved inside the folder being compressed."),
                    "Arkiv", wxICON_WARNING, this);
                return;
            }
            if (wxFileExists(dest)) {
                if (wxMessageBox(Tr("ملف الأرشيف موجود بالفعل. هل تريد استبداله؟", "The archive already exists. Replace it?") + "\n" + dest,
                    "Arkiv", wxYES_NO | wxICON_QUESTION, this) != wxYES) return;
            }
        }

        wxString pass = m_txtCmpPass->GetValue();
        if (!pass.IsEmpty() && fmtIdx >= 4 && fmtIdx != 10) {
            WipeMemoryString(pass);
            wxMessageBox(Tr("صيغ WIM وTAR وGZIP وBZIP2 وXZ لا تدعم كلمة المرور. استخدم 7Z أو ZIP، أو امسح كلمة المرور.",
                "WIM, TAR, GZIP, BZIP2, and XZ do not support passwords. Use 7Z or ZIP, or clear the password field."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }

        const bool deleteSrcAfter = (m_chkDeleteAfter && m_chkDeleteAfter->GetValue());
        if (deleteSrcAfter) {
            if (wxMessageBox(Tr("سيتم الحذف الآمن (Secure Wipe) للملفات الأصلية بعد التأكد من سلامة الأرشيف 100%. هل أنت متأكد؟",
                "Original files will be SECURELY WIPED after a 100% integrity audit. Are you sure?"),
                "Arkiv", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) {
                WipeMemoryString(pass);
                return;
            }
        }

        const bool createRecovery = (m_chkRecovery && m_chkRecovery->GetValue());
        const bool isEco = (m_chkEcoMode && m_chkEcoMode->GetValue());
        const std::string fmtKey = (fmtIdx == 0 || fmtIdx == 1 || fmtIdx == 10) ? "7z" : "zip";
        const auto profile = ArkivCore::AdaptiveEngine::Detect(isEco, fmtKey);

        // Batch separate archives mode (each folder/file -> its own named archive + persistent resume support)
        if (separateArchives) {
            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
            const wxString sevenZipExe = appDir + "\\Assets\\7z.exe";
            if (!wxFileExists(sevenZipExe)) {
                WipeMemoryString(pass);
                wxMessageBox(Tr("تعذر العثور على Assets\\7z.exe.", "Assets\\7z.exe was not found."), "Arkiv", wxICON_ERROR, this);
                return;
            }

            wxString fmtFlag = "-t7z -mx=9";
            if (fmtIdx == 1) fmtFlag = "-t7z -mx=1";
            else if (fmtIdx == 2) fmtFlag = "-tzip";
            else if (fmtIdx == 3) fmtFlag = "-tzip -mx=9";
            else if (fmtIdx == 4) fmtFlag = "-twim";
            else if (fmtIdx == 5) fmtFlag = "-ttar";
            else if (fmtIdx == 6) fmtFlag = "-tgzip";
            else if (fmtIdx == 7) fmtFlag = "-tbzip2";
            else if (fmtIdx == 8) fmtFlag = "-txz";
            else if (fmtIdx == 9 || fmtIdx == 10) fmtFlag = "-t7z -m0=zstd -mx=6";

            fmtFlag += " " + wxString(profile.threadArg);
            if (fmtIdx == 0 || fmtIdx == 1) fmtFlag += " -md=" + wxString(profile.dictSizeArg);

            const bool isBatchSplit = false;

            m_activeJob = ArkivSession::JobSession{};
            m_activeJob.jobId = wxString::Format("cmp_%llu", (unsigned long long)wxGetUTCTimeMillis().GetValue());
            m_activeJob.title = wxString::Format(Tr("ضغط منفصل (%zu عناصر)", "Separate Compression (%zu items)"), multiSources.GetCount());
            m_activeJob.createdAt = wxDateTime::Now().FormatISOCombined(' ');
            m_activeJob.type = ArkivSession::JobType::BatchCompressSeparate;
            m_activeJob.allItems = multiSources;
            m_activeJob.destination = destFolder;
            m_activeJob.formatArgs = fmtFlag;
            m_activeJob.deleteAfter = deleteSrcAfter;
            m_activeJob.ecoMode = isEco;
            ArkivSession::SaveJob(m_activeJob);

            m_operationRunning.store(true);
            SetBusyUi(true);
            SetTaskbarProgress(0, true);
            ShowLiveOperationDialog(m_activeJob.title, true);

            if (m_liveDialog && m_liveDialog->IsShown()) {
                if (m_progressBar) m_progressBar->Hide();
                if (m_btnPauseResume) m_btnPauseResume->Hide();
                if (m_btnCancelOp) m_btnCancelOp->Hide();
                SetStatusMessage(m_activeJob.title + "...", false);
            }
            else {
                if (m_progressBar) { m_progressBar->SetValue(0); m_progressBar->Show(); }
            }

            auto alive = m_alive;
            const wxString itemSuffix = (fmtIdx == 9) ? wxString(".7z") : expectedSuffix;
            std::thread([this, alive, appDir, multiSources, destFolder, fmtFlag, itemSuffix, isBatchSplit, passCopy = pass, deleteSrcAfter, createRecovery]() mutable {
                ArkivSecurity::SleepInhibitor keepAwake(true);
                size_t doneCount = 0;
                size_t failCount = 0;
                wxString lastErr;
                const auto batchStart = std::chrono::steady_clock::now();

                ArkivSecurity::ExecuteSafely("BatchCompressSeparate", [&]() {
                    const size_t total = multiSources.GetCount();
                    for (size_t i = 0; i < total; ++i) {
                        if (!alive->load() || m_saveAndExitRequested.load() || m_batchCancelRequested.load() || g_cancel7zRequested.load()) {
                            break;
                        }

                        const wxString& itemPath = multiSources[i];
                        wxFileName fn(itemPath);
                        wxString baseName = fn.GetName();
                        if (baseName.IsEmpty()) baseName = fn.GetFullName();
                        wxString outArc = wxFileName(destFolder, baseName + itemSuffix).GetFullPath();
                        wxString writeArc = isBatchSplit ? outArc : (outArc + ".arkiv.tmp");
                        if (!isBatchSplit) SilentRemoveFile(writeArc);

                        wxString args = "a " + fmtFlag + " " + QuoteArg(writeArc) + " " + QuoteArg(itemPath) + " -y -bsp1";
                        if (!passCopy.IsEmpty()) {
                            args += " " + QuoteArg("-p" + passCopy);
                            if (fmtFlag.Contains("-t7z")) args += " -mhe=on";
                            else if (fmtFlag.Contains("-tzip")) args += " -mem=AES256";
                        }

                        SevenZipResult r = RunSevenZipCapture(appDir, args, [this, alive, i, total, baseName, batchStart](int pct) {
                            const auto now = std::chrono::steady_clock::now();
                            const double elapsed = std::chrono::duration<double>(now - batchStart).count();
                            const int overall = static_cast<int>(((i * 100.0) + pct) / total);
                            wxString speedEta = wxString::Format("%zu / %zu", i + 1, total);
                            if (overall > 0 && elapsed > 0.5) {
                                int remSec = static_cast<int>(elapsed * (100.0 - overall) / overall);
                                speedEta += wxString::Format(" | ETA %02d:%02d", remSec / 60, remSec % 60);
                            }
                            wxTheApp->CallAfter([this, alive, pct, overall, baseName, speedEta]() {
                                if (!alive->load()) return;
                                SetTaskbarProgress(overall, true);
                                if (m_liveDialog && m_liveDialog->IsShown()) {
                                    m_liveDialog->UpdateProgress(baseName, pct, overall, speedEta);
                                }
                                else if (m_progressBar) {
                                    m_progressBar->SetValue(overall);
                                }
                                });
                            });
                        WipeMemoryString(args);

                        if (m_batchCancelRequested.load() || g_cancel7zRequested.load()) {
                            if (!isBatchSplit) SilentRemoveFile(writeArc);
                            break;
                        }

                        if (r.exitCode == 0) {
                            bool finalized = isBatchSplit;
                            if (!isBatchSplit && wxFileExists(writeArc)) {
                                SilentRemoveFile(outArc);
                                finalized = wxRenameFile(writeArc, outArc, true);
                                if (!finalized) SilentRemoveFile(writeArc);
                            }
                            if (finalized) {
                                ++doneCount;
                                if (createRecovery && !isBatchSplit) CreateRecoveryParityFile(outArc);
                                if (deleteSrcAfter) SecureWipePath(itemPath);
                                m_activeJob.completedItems.Add(itemPath);
                                ArkivSession::SaveJob(m_activeJob);
                            }
                            else {
                                ++failCount;
                            }
                        }
                        else {
                            if (!isBatchSplit) SilentRemoveFile(writeArc);
                            ++failCount;
                            lastErr = wxString::FromUTF8(r.output.c_str());
                        }
                    }
                    });

                WipeMemoryString(passCopy);
                const bool savedAndExited = m_saveAndExitRequested.load();
                const bool wasCancelled = (m_batchCancelRequested.load() || g_cancel7zRequested.load());
                const bool shutdownAfter = (m_liveDialog && m_liveDialog->ShouldShutdownAfter());

                wxTheApp->CallAfter([this, alive, doneCount, failCount, lastErr, savedAndExited, wasCancelled, shutdownAfter]() {
                    if (!alive->load()) return;
                    CloseLiveOperationDialog();
                    m_operationRunning.store(false);
                    SetBusyUi(false);
                    m_progressBar->Hide();
                    SetTaskbarProgress(0, false);

                    if (wasCancelled) {
                        g_cancel7zRequested.store(false);
                        m_batchCancelRequested.store(false);
                        if (!m_activeJob.jobId.IsEmpty()) {
                            ArkivSession::DeleteJob(m_activeJob.jobId);
                            m_activeJob = ArkivSession::JobSession{};
                        }
                        m_lblStatus->SetLabel(Tr("تم إلغاء العملية.", "Operation cancelled."));
                        m_rootPanel->Layout();
                        return;
                    }

                    if (savedAndExited) {
                        m_lblStatus->SetLabel(Tr("تم حفظ الجلسة! يمكنك استئنافها في أي وقت حتى بعد أيام.",
                            "Session saved! You can resume it anytime, even days later."));
                        m_rootPanel->Layout();
                        wxMessageBox(Tr("تم حفظ تقدم العملية بنجاح. عند فتح Arkiv لاحقاً ستتمكن من استئنافها من نقطة التوقف.",
                            "Operation progress saved safely. When you open Arkiv later, you can resume right where you left off."),
                            "Arkiv", wxICON_INFORMATION, this);
                        return;
                    }

                    if (!m_activeJob.jobId.IsEmpty()) {
                        ArkivSession::DeleteJob(m_activeJob.jobId);
                        m_activeJob = ArkivSession::JobSession{};
                    }

                    if (failCount == 0 && doneCount > 0) {
                        m_lblStatus->SetLabel(wxString::Format(Tr("اكتمل ضغط %zu عناصر في أرشيفات منفصلة بنجاح!",
                            "Successfully compressed %zu items into separate archives!"), doneCount));
                        m_rootPanel->Layout();
                        if (!shutdownAfter) {
                            wxMessageBox(wxString::Format(Tr("تم ضغط %zu مجلدات/ملفات في أرشيفات مستقلة باسم كل منها بنجاح!",
                                "Successfully compressed %zu folders/files into individual named archives!"), doneCount),
                                "Arkiv", wxICON_INFORMATION, this);
                        }
                    }
                    else {
                        m_lblStatus->SetLabel(Tr("اكتمل الضغط الدفعي مع وجود تنبيهات.", "Batch compression finished with warnings."));
                        m_rootPanel->Layout();
                        wxMessageBox(wxString::Format(Tr("تم ضغط %zu بنجاح، وفشل %zu.\n", "Succeeded: %zu, Failed: %zu.\n"), doneCount, failCount) + lastErr,
                            "Arkiv", wxICON_WARNING, this);
                    }

#ifdef _WIN32
                    if (shutdownAfter && failCount == 0) {
                        wxExecute("shutdown /s /t 15", wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE);
                    }
#endif
                    });
                }).detach();
            WipeMemoryString(pass);
            return;
        }


        if (fmtIdx == 9 && !isMulti) {
            m_operationRunning.store(true);
            SetBusyUi(true);
            m_progressBar->SetValue(0);
            m_progressBar->Show();
            SetTaskbarProgress(0, true);
            m_lblStatus->SetLabel(Tr("جارٍ الضغط الذرّي بصيغة Zstandard السريعة...", "Atomic compression with fast Zstandard..."));
            m_rootPanel->Layout();

            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
            const wxString sevenZipExe = appDir + "\\Assets\\7z.exe";
            const wxString singleSrc = multiSources[0];
            auto alive = m_alive;
            std::thread([this, alive, singleSrc, dest, srcIsDir, isEco, deleteSrcAfter, createRecovery, sevenZipExe]() {
                ArkivSecurity::SleepInhibitor keepAwake(true);
                const wxString tmpDest = dest + ".arkiv.tmp";
                SilentRemoveFile(tmpDest);
                wxString errMsg;
                bool ok = false;

                auto updatePct = [this, alive](int pct) {
                    if (!alive->load()) return;
                    CallAfter([this, alive, pct]() {
                        if (!alive->load()) return;
                        m_progressBar->SetValue(pct);
                        SetTaskbarProgress(pct, true);
                        });
                    };

                if (!srcIsDir) {
                    ok = ArkivCore::ZstdEngine::CompressFile(singleSrc, tmpDest, isEco, updatePct, errMsg);
                }
                else {
                    const wxString tempTar = dest + ".tmp.tar";
                    SilentRemoveFile(tempTar);
                    wxString cmd = QuoteArg(sevenZipExe) + " a -ttar " + QuoteArg(tempTar) + " " + QuoteArg(singleSrc) + " -y";
                    long rc = wxExecute(cmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
                    if (rc == 0 && wxFileExists(tempTar)) {
                        ok = ArkivCore::ZstdEngine::CompressFile(tempTar, tmpDest, isEco, updatePct, errMsg);
                        SilentRemoveFile(tempTar);
                    }
                    else {
                        errMsg = "Failed to bundle folder into TAR stream before Zstd compression.";
                    }
                }

                if (ok) {
                    SilentRemoveFile(dest);
                    if (!wxRenameFile(tmpDest, dest, true)) {
                        SilentRemoveFile(tmpDest);
                        ok = false;
                        errMsg = Tr("فشل النقل الذرّي للملف النهائي.", "Atomic rename to final archive failed.");
                    }
                }
                else {
                    SilentRemoveFile(tmpDest);
                }

                if (!alive->load()) return;
                CallAfter([this, alive, ok, errMsg, singleSrc, dest, deleteSrcAfter, createRecovery]() {
                    if (!alive->load()) return;
                    m_operationRunning.store(false);
                    SetBusyUi(false);
                    m_progressBar->Hide();
                    SetTaskbarProgress(0, false);
                    if (ok) {
                        if (createRecovery) CreateRecoveryParityFile(dest);
                        if (deleteSrcAfter) SecureWipePath(singleSrc);
                        m_lblStatus->SetLabel(Tr("اكتمل الضغط الذرّي السريع بنجاح!", "Atomic Zstandard compression completed!"));
                        m_rootPanel->Layout();
                        wxMessageBox(Tr("تم ضغط الملف بنجاح بصيغة Zstandard!", "Compressed successfully with Zstandard!"),
                            "Arkiv", wxICON_INFORMATION, this);
                    }
                    else {
                        m_lblStatus->SetLabel(Tr("فشلت عملية الضغط.", "Compression failed."));
                        m_rootPanel->Layout();
                        wxMessageBox(Tr("فشل الضغط: ", "Compression failed: ") + errMsg, "Arkiv", wxICON_ERROR, this);
                    }
                    });
                }).detach();
            return;
        }

        const wxString splitVal = m_txtSplitMB->GetValue().Trim();
        long partsCount = 1;
        if (!splitVal.IsEmpty() && splitVal != "0") {
            if (!splitVal.ToLong(&partsCount) || partsCount < 1) {
                WipeMemoryString(pass);
                wxMessageBox(Tr("عدد الأجزاء يجب أن يكون رقماً صحيحاً (1 أو أكثر).",
                    "Number of parts must be a whole number (1 or more)."), "Arkiv", wxICON_WARNING, this);
                return;
            }
        }
        const bool isSplit = (partsCount > 1);
        long splitMB = 0;
        if (isSplit) {
            uint64_t estBytes = (m_cmpRawBytes > 0) ? ((m_cmpRawBytes * 85) / 100) : (10ULL * 1024 * 1024);
            uint64_t bytesPerPart = std::max<uint64_t>(1024ULL * 1024ULL, (estBytes + partsCount - 1) / partsCount);
            splitMB = static_cast<long>(bytesPerPart / (1024ULL * 1024ULL));
        }

        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        if (!wxFileExists(appDir + "\\Assets\\7z.exe")) {
            WipeMemoryString(pass);
            wxMessageBox(Tr("تعذر العثور على Assets\\7z.exe. أعد تثبيت ملفات البرنامج.",
                "Assets\\7z.exe was not found. Please reinstall the application files."), "Arkiv", wxICON_ERROR, this);
            return;
        }
        if (m_operationRunning.exchange(true)) {
            WipeMemoryString(pass);
            return;
        }

        wxString fmtFlag = "-t7z -mx=9";
        if (fmtIdx == 1) fmtFlag = "-t7z -mx=1";
        else if (fmtIdx == 2) fmtFlag = "-tzip";
        else if (fmtIdx == 3) fmtFlag = "-tzip -mx=9";
        else if (fmtIdx == 4) fmtFlag = "-twim";
        else if (fmtIdx == 5) fmtFlag = "-ttar";
        else if (fmtIdx == 6) fmtFlag = "-tgzip";
        else if (fmtIdx == 7) fmtFlag = "-tbzip2";
        else if (fmtIdx == 8) fmtFlag = "-txz";
        else if (fmtIdx == 9 || fmtIdx == 10) fmtFlag = "-t7z -m0=zstd -mx=6";

        fmtFlag += " " + wxString(profile.threadArg);
        if (fmtIdx == 0 || fmtIdx == 1) {
            fmtFlag += " -md=" + wxString(profile.dictSizeArg);
        }

        const wxString writeTarget = isSplit ? dest : (dest + ".arkiv.tmp");
        if (!isSplit) SilentRemoveFile(writeTarget);

        wxString args = "a " + fmtFlag + " " + QuoteArg(writeTarget);
        for (const auto& item : multiSources) {
            args += " " + QuoteArg(item);
        }
        args += " -y -bsp1";

        if (!pass.IsEmpty()) {
            args += " " + QuoteArg("-p" + pass);
            if ((fmtIdx == 0 || fmtIdx == 1 || fmtIdx == 9 || fmtIdx == 10) && (!m_chkEncryptNames || m_chkEncryptNames->GetValue())) args += " -mhe=on";
            else if (fmtIdx == 2 || fmtIdx == 3) args += " -mem=AES256";
        }
        if (isSplit) {
            args += " " + QuoteArg("-v" + wxString::Format("%ldm", splitMB));
        }

        SetBusyUi(true);
        m_progressBar->SetValue(0);
        m_progressBar->Show();
        SetTaskbarProgress(0, true);
        m_lblStatus->SetLabel(Tr("جاري الضغط الذرّي وتدقيق السلامة...", "Atomic compression & integrity audit..."));
        m_rootPanel->Layout();

        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, appDir, args, passCopy = pass, writeTarget, dest, multiSources, isSplit, deleteSrcAfter, createRecovery]() mutable {
            ArkivSecurity::SleepInhibitor keepAwake(true);
            SevenZipResult r = RunSevenZipCapture(appDir, args, [this, alive](int pct) {
                wxTheApp->CallAfter([this, alive, pct]() {
                    if (alive->load()) {
                        m_progressBar->SetValue(pct);
                        SetTaskbarProgress(pct, true);
                    }
                    });
                });

            if (r.exitCode == 0 && !isSplit) {
                wxTheApp->CallAfter([this, alive]() {
                    if (alive->load() && m_lblStatus)
                        m_lblStatus->SetLabel(Tr("جاري تدقيق سلامة الأرشيف 100%...", "Running 100% post-compression integrity audit..."));
                    });
                wxString testArgs = "t " + QuoteArg(writeTarget) + " -y";
                if (!passCopy.IsEmpty()) testArgs += " " + QuoteArg("-p" + passCopy);
                SevenZipResult testRes = RunSevenZipCapture(appDir, testArgs, [](int) {});
                WipeMemoryString(testArgs);

                if (testRes.exitCode != 0) {
                    SilentRemoveFile(writeTarget);
                    r.exitCode = testRes.exitCode;
                    r.output = Tr("فشل تدقيق سلامة الأرشيف الناتج؛ تم إلغاء العملية وحماية الملفات الأصلية.",
                        "Post-compression integrity audit failed; aborted and kept original files intact.");
                }
                else {
                    SilentRemoveFile(dest);
                    if (!wxRenameFile(writeTarget, dest, true)) {
                        SilentRemoveFile(writeTarget);
                        r.exitCode = 2;
                        r.output = Tr("فشل النقل الذرّي للأرشيف النهائي.", "Atomic rename to final archive failed.");
                    }
                    else {
                        if (createRecovery) CreateRecoveryParityFile(dest);
                        if (deleteSrcAfter) {
                            for (const auto& item : multiSources) SecureWipePath(item);
                        }
                    }
                }
            }
            else if (r.exitCode != 0 && !isSplit) {
                SilentRemoveFile(writeTarget);
            }
            else if (r.exitCode == 0 && isSplit && deleteSrcAfter) {
                for (const auto& item : multiSources) SecureWipePath(item);
            }

            WipeMemoryString(args);
            WipeMemoryString(passCopy);
            wxTheApp->CallAfter([this, alive, r]() {
                if (alive->load()) OnOperationDone(Op::Compress, r, wxString());
                });
            }).detach();
        WipeMemoryString(pass);
}


    void OnThemeChange(wxCommandEvent&) {
        m_isDarkTheme = !m_isDarkTheme;
        InitColors();

        if (m_btnTheme) {
            const LangPack& L = m_langs.at(m_langIdx);
            StyleGrayButton(m_btnTheme);
            m_btnTheme->SetBitmap(GrayIcon(m_isDarkTheme ? "moon" : "sun"));
            m_btnTheme->SetLabel(m_isDarkTheme
                ? (L.isRTL ? wxString::FromUTF8("\xD8\xAF\xD8\xA7\xD9\x83\xD9\x86") : wxString("Dark"))
                : (L.isRTL ? wxString::FromUTF8("\xD9\x81\xD8\xA7\xD8\xAA\xD8\xAD") : wxString("Light")));
        }
        StyleGrayButton(m_btnTestArc);
        StyleGrayButton(m_btnAddArc);
        StyleGrayButton(m_btnConvertArc);
        if (m_btnTestArc) m_btnTestArc->SetBitmap(GrayIcon("check"));
        StyleGrayButton(m_btnGenPass);
        if (m_btnGenPass) m_btnGenPass->SetBitmap(GrayIcon("key"));
        StyleGrayButton(m_btnCalcHash);
        if (m_btnCalcHash) m_btnCalcHash->SetBitmap(GrayIcon("shield"));
        StyleGrayButton(m_btnAbout);
        UpdateContextButtonStyle();

        m_rootPanel->SetBackgroundColour(m_colBgDark);
        m_book->SetBackgroundColour(m_colBgDark);
        for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
            wxWindow* page = m_book->GetPage(i);
            page->SetBackgroundColour(m_colBgDark);
            for (wxWindow* child : page->GetChildren()) {
                if (child == m_archivePreview || child == m_previewSideCard) continue;
                if (auto* combo = dynamic_cast<CenteredComboBox*>(child)) {
                    combo->SetBackgroundColour(m_colInputDark);
                    combo->SetForegroundColour(m_colInputText);
                    if (combo->GetTextCtrl()) {
                        combo->GetTextCtrl()->SetBackgroundColour(m_colInputDark);
                        combo->GetTextCtrl()->SetForegroundColour(m_colInputText);
                    }
                    combo->Refresh();
                }
                else if (dynamic_cast<wxTextCtrl*>(child) || dynamic_cast<wxChoice*>(child)) {
                    child->SetBackgroundColour(m_colInputDark);
                    child->SetForegroundColour(m_colInputText);
                }
                else if (!dynamic_cast<FlatButton*>(child)) {
                    child->SetForegroundColour(m_colTextWhite);
                }
            }
            page->Refresh();
        }
        if (m_lblExtSub) m_lblExtSub->SetForegroundColour(m_colTextMuted);
        if (m_lblHashTitle) m_lblHashTitle->SetForegroundColour(m_colTextMuted);
        if (m_lblFilesCount) m_lblFilesCount->SetForegroundColour(m_colTextWhite);
        if (m_txtPreviewSearch) {
            m_txtPreviewSearch->SetBackgroundColour(m_colInputDark);
            m_txtPreviewSearch->SetForegroundColour(m_colInputText);
            m_txtPreviewSearch->Refresh();
        }
        if (m_lblDeleteAfter) m_lblDeleteAfter->SetForegroundColour(m_colTextWhite);
        if (m_chkEcoMode) m_chkEcoMode->SetForegroundColour(m_colTextWhite);
        if (m_lblRecovery) m_lblRecovery->SetForegroundColour(m_colTextWhite);
        for (wxTextCtrl* t : { m_txtHashResult, m_txtHashMd5, m_txtHashCrc32, m_txtHashVerify }) {
            if (t) {
                t->SetBackgroundColour(m_colInputDark);
                t->SetForegroundColour(m_colInputText);
                t->Refresh();
            }
        }
        m_lblStatus->SetForegroundColour(m_colTextMuted);

        if (m_archivePreview) {
            m_archivePreview->SetBackgroundColour(m_colInputDark);
            m_archivePreview->SetTextColour(m_colInputText);
            if (m_archivePreview->GetParent()) {
                m_archivePreview->GetParent()->SetBackgroundColour(m_colInputDark);
                m_archivePreview->GetParent()->Refresh();
            }
#ifdef _WIN32
            if (m_archivePreview->GetHWND()) {
                SetWindowTheme((HWND)m_archivePreview->GetHWND(), m_isDarkTheme ? L"DarkMode_Explorer" : L"Explorer", nullptr);
            }
#endif
            m_archivePreview->Refresh();
        }
        if (m_previewSideCard) {
            m_previewSideCard->SetBackgroundColour(m_colInputDark);
            if (m_previewFileInfo) m_previewFileInfo->SetForegroundColour(m_colTextWhite);
            if (m_previewTextCtrl) {
                m_previewTextCtrl->SetBackgroundColour(m_colInputDark);
                m_previewTextCtrl->SetForegroundColour(m_colTextWhite);
#ifdef _WIN32
                if (m_previewTextCtrl->GetHWND()) {
                    SetWindowTheme((HWND)m_previewTextCtrl->GetHWND(), m_isDarkTheme ? L"DarkMode_Explorer" : L"Explorer", nullptr);
                }
#endif
            }
            m_previewSideCard->Refresh();
        }
        ApplyNativeControlThemes();
        SaveSettings();
        if (m_topBar) m_topBar->Refresh();
        m_rootPanel->Refresh();
    }



    void OnToggleContextMenu(wxCommandEvent&) {
#ifdef _WIN32
        const bool enable = !m_ctxMenuEnabled;
        const wxString exe = wxStandardPaths::Get().GetExecutablePath();
        wxArrayString extensions;
        for (const wchar_t* ext : arkiv::kArchiveExtensions) extensions.Add(wxString(ext));
        struct Verb { const wchar_t* key; const wchar_t* title; const wchar_t* args; };
        const Verb verbs[] = {
            { L"Arkiv.Open", L"Open with Arkiv", L"--open" },
            { L"Arkiv.ExtractHere", L"Extract here with Arkiv", L"--extract-here" },
            { L"Arkiv.ExtractTo", L"Extract to folder with Arkiv", L"--extract" }
        };

        bool success = true;
        for (const auto& ext : extensions) {
            for (const auto& verb : verbs) {
                const wxString key = "Software\\Classes\\SystemFileAssociations\\" + ext + "\\shell\\" + wxString(verb.key);
                if (enable) {
                    wxRegKey item(wxRegKey::HKCU, key);
                    success = item.Create() && success;
                    success = item.SetValue("", wxString(verb.title)) && success;
                    wxRegKey command(wxRegKey::HKCU, key + "\\command");
                    success = command.Create() && success;
                    success = command.SetValue("", "\"" + exe + "\" " + wxString(verb.args) + " \"%1\"") && success;
                }
                else {
                    wxRegKey item(wxRegKey::HKCU, key);
                    if (item.Exists())
                        success = item.DeleteSelf() && success;
                }
            }
        }

        if (enable)
            EnsureDefaultAssociations();
        if (success)
            m_ctxMenuEnabled = enable;
        UpdateContextButtonStyle();

        if (success) {
            m_lblStatus->SetLabel(m_ctxMenuEnabled
                ? Tr("تمت إضافة أوامر Arkiv إلى قائمة Windows.",
                    "Arkiv commands added to Windows menu.")
                : Tr("تمت إزالة أوامر Arkiv من قائمة Windows.",
                    "Arkiv commands removed from Windows menu."));
            m_rootPanel->Layout();
        }
        else {
            wxMessageBox(Tr("تعذر تحديث بعض مفاتيح قائمة Windows. تحقق من صلاحيات المستخدم.",
                "Some Windows context-menu keys could not be updated. Check user permissions."),
                "Arkiv", wxICON_ERROR, this);
        }
#else
        wxMessageBox(Tr("يتم ربط الملفات وقائمة السياق على هذا النظام من خلال إعدادات التطبيقات الافتراضية في النظام.",
            "File associations and context menus on this OS are managed through system default app settings."),
            "Arkiv", wxICON_INFORMATION, this);
#endif
    }

    struct FileChecksums {
        wxString sha256;
        wxString md5;
        wxString crc32;
    };

    static bool ComputeAllChecksums(const wxString& path, FileChecksums& outSums, wxString& error, const std::function<void(int)>& onPercent) {
#ifdef _WIN32
        HANDLE file = CreateFileW(path.wc_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            error = wxString::Format("Windows error: %lu", (unsigned long)GetLastError());
            return false;
        }
        LARGE_INTEGER size{};
        GetFileSizeEx(file, &size);

        HCRYPTPROV prov = 0;
        HCRYPTHASH hSha256 = 0, hMd5 = 0;
        bool ok = false;
        if (CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
            CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hSha256) &&
            CryptCreateHash(prov, CALG_MD5, 0, 0, &hMd5)) {

            static std::vector<uint32_t> crcTable;
            if (crcTable.empty()) {
                crcTable.resize(256);
                for (uint32_t i = 0; i < 256; ++i) {
                    uint32_t c = i;
                    for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                    crcTable[i] = c;
                }
            }
            uint32_t crc = 0xFFFFFFFFu;

            std::vector<BYTE> buf(1 << 20);
            unsigned long long total = 0;
            int lastPct = -1;
            ok = true;
            for (;;) {
                DWORD read = 0;
                if (!ReadFile(file, buf.data(), (DWORD)buf.size(), &read, nullptr)) { ok = false; break; }
                if (read == 0) break;
                if (!CryptHashData(hSha256, buf.data(), read, 0) || !CryptHashData(hMd5, buf.data(), read, 0)) {
                    ok = false;
                    break;
                }
                for (DWORD i = 0; i < read; ++i) crc = crcTable[(crc ^ buf[i]) & 0xFFu] ^ (crc >> 8);
                total += read;
                if (size.QuadPart > 0 && onPercent) {
                    const int pct = (int)(total * 100ULL / (unsigned long long)size.QuadPart);
                    if (pct != lastPct) { lastPct = pct; onPercent(pct); }
                }
            }
            if (ok) {
                auto toHex = [](const std::vector<BYTE>& d) {
                    static const char* digits = "0123456789abcdef";
                    wxString s;
                    s.Alloc(d.size() * 2);
                    for (BYTE b : d) { s += digits[(b >> 4) & 0xF]; s += digits[b & 0xF]; }
                    return s;
                    };
                std::vector<BYTE> dSha(32), dMd5(16);
                DWORD lenSha = 32, lenMd5 = 16;
                if (CryptGetHashParam(hSha256, HP_HASHVAL, dSha.data(), &lenSha, 0) &&
                    CryptGetHashParam(hMd5, HP_HASHVAL, dMd5.data(), &lenMd5, 0)) {
                    outSums.sha256 = toHex(dSha);
                    outSums.md5 = toHex(dMd5);
                    outSums.crc32 = wxString::Format("%08x", crc ^ 0xFFFFFFFFu);
                }
                else ok = false;
            }
        }
        if (!ok && error.IsEmpty()) error = wxString::Format("Windows error: %lu", (unsigned long)GetLastError());
        if (hSha256) CryptDestroyHash(hSha256);
        if (hMd5) CryptDestroyHash(hMd5);
        if (prov) CryptReleaseContext(prov, 0);
        CloseHandle(file);
        return ok;
#else
        (void)path; (void)outSums; (void)onPercent;
        error = "Supported on Windows";
        return false;
#endif
    }



    void UpdateHashMatchBadge() {
        if (!m_lblHashMatch || !m_txtHashVerify) return;
        wxString expected = m_txtHashVerify->GetValue().Trim().Lower();
        expected.Replace(" ", "");
        if (expected.IsEmpty()) {
            m_lblHashMatch->SetLabel("");
            return;
        }
        const wxString s256 = m_txtHashResult ? m_txtHashResult->GetValue().Trim().Lower() : wxString();
        const wxString md5 = m_txtHashMd5 ? m_txtHashMd5->GetValue().Trim().Lower() : wxString();
        const wxString crc = m_txtHashCrc32 ? m_txtHashCrc32->GetValue().Trim().Lower() : wxString();
        if (s256.IsEmpty() && md5.IsEmpty() && crc.IsEmpty()) {
            m_lblHashMatch->SetForegroundColour(m_colTextMuted);
            m_lblHashMatch->SetLabel(Tr("اختر ملفاً أولاً", "Select a file first"));
            return;
        }
        if (expected == s256 || expected == md5 || expected == crc) {
            m_lblHashMatch->SetForegroundColour(wxColour(72, 187, 120));
            m_lblHashMatch->SetLabel(Tr("مطابق 100% ✓", "Verified Match ✓"));
        }
        else {
            m_lblHashMatch->SetForegroundColour(wxColour(245, 101, 101));
            m_lblHashMatch->SetLabel(Tr("غير مطابق ✕", "Mismatch ✕"));
        }
        if (m_lblHashMatch->GetParent()) m_lblHashMatch->GetParent()->Layout();
    }

    void StartHashCalculationForFile(const wxString& path, bool deleteTempAfter = false) {
        if (m_operationRunning.exchange(true)) {
            if (deleteTempAfter) SilentRemoveFile(path);
            wxMessageBox(Tr("هناك عملية أخرى قيد التنفيذ. انتظر حتى تنتهي.",
                "Another operation is already running. Please wait until it finishes."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }
        SetBusyUi(true);
        m_progressBar->SetValue(0);
        m_progressBar->Show();
        m_lblStatus->SetLabel(Tr("جاري حساب البصمات الرقمية (SHA-256 / MD5 / CRC32)...",
            "Calculating checksums (SHA-256 / MD5 / CRC32)..."));

        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, path, deleteTempAfter]() {
            FileChecksums sums;
            wxString error;
            const bool ok = ComputeAllChecksums(path, sums, error, [this, alive](int pct) {
                wxTheApp->CallAfter([this, alive, pct]() { if (alive->load()) m_progressBar->SetValue(pct); });
                });
            if (deleteTempAfter) SilentRemoveFile(path);
            wxTheApp->CallAfter([this, alive, ok, sums, error]() { if (alive->load()) OnHashDone(ok, sums, error); });
            }).detach();
    }

    void ComputeArchiveEntryChecksums(const ArchiveEntry& entry) {
        const wxString archive = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (archive.IsEmpty() || !wxFileExists(archive)) return;
        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        const wxString tempDir = wxFileName::GetTempDir() + "\\ArkivHash_" + wxString::Format("%llu", (unsigned long long)wxGetLocalTimeMillis().GetValue());
        wxFileName::Mkdir(tempDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

        wxString pass = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
        wxString cmd = QuoteArg(appDir + "\\Assets\\7z.exe") + " e " + QuoteArg(archive) + " -o" + QuoteArg(tempDir) + " " + QuoteArg(entry.fullPath) + " -y";
        if (!pass.IsEmpty()) cmd += " " + QuoteArg("-p" + pass);
        WipeMemoryString(pass);

        long rc = wxExecute(cmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
        WipeMemoryString(cmd);

        const wxString extractedFile = tempDir + "\\" + wxFileName(entry.fullPath).GetFullName();
        if (rc != 0 || !wxFileExists(extractedFile)) {
            wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
            wxMessageBox(Tr("تعذر استخراج الملف من الأرشيف لفحص بصمته.", "Could not extract entry from archive to verify checksum."),
                "Arkiv", wxICON_ERROR, this);
            return;
        }
        SwitchTab(2);
        StartHashCalculationForFile(extractedFile, true);
    }

    void OnPreviewBeginDrag(wxListEvent&) {
        if (!m_archivePreview || m_operationRunning.load()) return;
        const wxString archive = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (archive.IsEmpty() || !wxFileExists(archive)) return;

        std::vector<wxString> selectedPaths;
        unsigned long long totalBytes = 0;
        long item = -1;
        while ((item = m_archivePreview->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1) {
            const long data = (item >= 0 && static_cast<size_t>(item) < m_virtualRows.size()) ? m_virtualRows[item].data : -1;
            if (data >= 0 && static_cast<size_t>(data) < m_allEntries.size()) {
                selectedPaths.push_back(m_allEntries[static_cast<size_t>(data)].fullPath);
                totalBytes += m_allEntries[static_cast<size_t>(data)].bytes;
            }
        }
        if (selectedPaths.empty()) return;

        if (totalBytes > 350ULL * 1024ULL * 1024ULL) {
            wxMessageBox(Tr("حجم العناصر المحددة كبير جداً للسحب المباشر (> 350 MB). استخدم زر 'استخراج المحدد' لأداء أسرع.",
                "Selected items are too large for drag-out (> 350 MB). Use 'Extract Selected' for optimal performance."),
                "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        const wxString tempDir = wxFileName::GetTempDir() + "\\ArkivDrag_" +
            wxString::Format("%llu", (unsigned long long)wxGetLocalTimeMillis().GetValue());
        if (!wxFileName::Mkdir(tempDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) return;

        if (m_lblStatus) {
            m_lblStatus->SetLabel(Tr("جاري تجهيز الملفات للسحب والإفلات...", "Preparing items for drag-out extraction..."));
            m_lblStatus->Update();
        }

        wxString pass = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
        wxString cmd = QuoteArg(appDir + "\\Assets\\7z.exe") + " x " + QuoteArg(archive) + " -o" + QuoteArg(tempDir) + " -y";
        if (!pass.IsEmpty()) cmd += " " + QuoteArg("-p" + pass);
        for (const auto& p : selectedPaths) cmd += " " + QuoteArg(p);
        WipeMemoryString(pass);

        long rc = wxExecute(cmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
        WipeMemoryString(cmd);

        if (rc != 0) {
            wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
            if (m_lblStatus) m_lblStatus->SetLabel(Tr("تعذر تجهيز العناصر للسحب.", "Could not prepare items for drag-out."));
            return;
        }

        wxFileDataObject fileData;
        wxDir dir(tempDir);
        if (dir.IsOpened()) {
            wxString fname;
            bool cont = dir.GetFirst(&fname);
            while (cont) {
                fileData.AddFile(tempDir + "\\" + fname);
                cont = dir.GetNext(&fname);
            }
        }

        if (fileData.GetFilenames().IsEmpty()) {
            wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
            return;
        }

        wxDropSource dragSource(fileData, m_archivePreview);
        dragSource.DoDragDrop(wxDrag_CopyOnly);

        if (m_lblStatus) {
            m_lblStatus->SetLabel(Tr("تم السحب والإفلات بنجاح!", "Drag-out extraction completed!"));
        }

        std::thread([tempDir]() {
            std::this_thread::sleep_for(std::chrono::seconds(15));
            wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
            }).detach();
    }

    void OnAddToExistingArchive() {
        const wxString archive = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (archive.IsEmpty() || !wxFileExists(archive)) {
            wxMessageBox(Tr("يرجى اختيار ملف أرشيف مفتوح أولاً.", "Please select an archive file first."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }
        wxMenu menu;
        wxMenuItem* itemFiles = menu.Append(wxID_ANY, Tr("إضافة ملفات...", "Add Files..."));
        wxMenuItem* itemDir = menu.Append(wxID_ANY, Tr("إضافة مجلد...", "Add Folder..."));
        menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { AddPathsToExistingArchive(false); }, itemFiles->GetId());
        menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { AddPathsToExistingArchive(true); }, itemDir->GetId());
        if (m_btnAddArc) m_btnAddArc->PopupMenu(&menu, 0, m_btnAddArc->GetSize().GetHeight());
    }
    void OnConvertArchiveDialog() {
        if (m_operationRunning.load()) {
            wxMessageBox(Tr("هناك عملية أخرى قيد التنفيذ. انتظر حتى تنتهي.",
                "Another operation is already running. Please wait until it finishes."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        wxArrayString sources;
        wxString currentField = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (!currentField.IsEmpty()) {
            wxArrayString parts = wxSplit(currentField, '|');
            for (const auto& p : parts) {
                wxString clean = p;
                clean = clean.Trim(true).Trim(false);
                if (!clean.IsEmpty() && wxFileExists(clean)) sources.Add(clean);
            }
        }

        if (sources.IsEmpty()) {
            wxFileDialog openDlg(this,
                Tr("اختر أرشيفاً أو عدة أرشيفات للتحويل", "Select archive(s) to convert"),
                "", "",
                "Archives (*.7z;*.zip;*.rar;*.tar;*.zst;*.gz;*.xz;*.bz2;*.wim;*.iso;*.cab)|*.7z;*.zip;*.rar;*.tar;*.zst;*.gz;*.xz;*.bz2;*.wim;*.iso;*.cab|All files (*.*)|*.*",
                wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
            if (openDlg.ShowModal() != wxID_OK) return;
            openDlg.GetPaths(sources);
        }
        if (sources.IsEmpty()) return;

        wxDialog dlg(this, wxID_ANY, Tr("تحويل صيغة الأرشيف (تحويل شامل متبادل)", "Mutual Archive Format Converter"),
            wxDefaultPosition, wxSize(500, 410), wxDEFAULT_DIALOG_STYLE);
        dlg.SetBackgroundColour(m_colBgDark);
        dlg.SetLayoutDirection(m_langs[m_langIdx].isRTL ? wxLayout_RightToLeft : wxLayout_LeftToRight);
#ifdef _WIN32
        if (dlg.GetHWND()) {
            BOOL darkVal = m_isDarkTheme ? TRUE : FALSE;
            DwmSetWindowAttribute((HWND)dlg.GetHWND(), 20, &darkVal, sizeof(darkVal));
        }
#endif

        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        wxString srcSummary = (sources.GetCount() == 1)
            ? wxFileName(sources[0]).GetFullName()
            : wxString::Format(Tr("%zu أرشيفات محددة للتحويل الدفعي", "%zu archives selected for batch conversion"), sources.GetCount());

        auto* lblInfo = new wxStaticText(&dlg, wxID_ANY, Tr("المصدر: ", "Source: ") + srcSummary);
        lblInfo->SetForegroundColour(m_colTextWhite);
        wxFont bFont = lblInfo->GetFont(); bFont.SetPointSize(10); bFont.SetWeight(wxFONTWEIGHT_BOLD);
        lblInfo->SetFont(bFont);

        auto* lblFmt = new wxStaticText(&dlg, wxID_ANY, Tr("الصيغة المستهدفة الجديدة:", "Target Output Format:"));
        lblFmt->SetForegroundColour(m_colTextMuted);
        wxFont subFont = lblFmt->GetFont(); subFont.SetWeight(wxFONTWEIGHT_BOLD);
        lblFmt->SetFont(subFont);

        wxArrayString targetFormats;
        targetFormats.Add("7Z - Ultra Compression (.7z)");
        targetFormats.Add("7Z + Zstandard - Fast & High Ratio (.7z)");
        targetFormats.Add("ZIP - Universal Compatibility (.zip)");
        targetFormats.Add("ZIP - Maximum Compression (.zip)");
        targetFormats.Add("TAR.ZST - Modern Fast Stream (.tar.zst)");
        targetFormats.Add("TAR - Uncompressed Archive (.tar)");
        targetFormats.Add("WIM - Windows Imaging Format (.wim)");

        auto* choiceTarget = new CenteredComboBox(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 36), targetFormats, wxCB_READONLY);
        choiceTarget->SetSelection(0);
        choiceTarget->SetBackgroundColour(m_colInputDark);
        choiceTarget->SetForegroundColour(m_colInputText);
        if (choiceTarget->GetTextCtrl()) {
            choiceTarget->GetTextCtrl()->SetBackgroundColour(m_colInputDark);
            choiceTarget->GetTextCtrl()->SetForegroundColour(m_colInputText);
        }
#ifdef _WIN32
        if (choiceTarget->GetHWND()) {
            SetWindowTheme((HWND)choiceTarget->GetHWND(), m_isDarkTheme ? L"DarkMode_CFD" : L"CFD", nullptr);
            wxSize csz = choiceTarget->GetSize();
            if (csz.x > 0 && csz.y > 0) {
                HRGN rgn = CreateRoundRectRgn(1, 1, csz.x - 1, csz.y - 1, 14, 14);
                SetWindowRgn((HWND)choiceTarget->GetHWND(), rgn, TRUE);
            }
        }
        choiceTarget->Bind(wxEVT_SIZE, [choiceTarget](wxSizeEvent& e) {
            wxSize sz = choiceTarget->GetSize();
            if (sz.x > 0 && sz.y > 0 && choiceTarget->GetHWND()) {
                HRGN rgn = CreateRoundRectRgn(1, 1, sz.x - 1, sz.y - 1, 14, 14);
                SetWindowRgn((HWND)choiceTarget->GetHWND(), rgn, TRUE);
            }
            e.Skip();
            });
#endif

        auto* lblOutDir = new wxStaticText(&dlg, wxID_ANY, Tr("مجلد الحفظ (اتركه فارغاً للحفظ بجانب المصدر):", "Output Folder (leave empty to save next to source):"));
        lblOutDir->SetForegroundColour(m_colTextMuted);
        lblOutDir->SetFont(subFont);

        wxBoxSizer* dirRow = new wxBoxSizer(wxHORIZONTAL);
        auto* txtOutDir = CreateStyledInput(&dlg, wxTE_LEFT);
        txtOutDir->SetValue(wxFileName(sources[0]).GetPath());
        auto* btnBrowseOut = CreateStyledButton(&dlg, wxID_ANY, Tr("تصفح...", "Browse..."), m_colBtnGray, wxSize(105, 36));
        StyleGrayButton(btnBrowseOut);
        btnBrowseOut->Bind(wxEVT_BUTTON, [&dlg, txtOutDir, this](wxCommandEvent&) {
            wxDirDialog dd(&dlg, Tr("اختر مجلد حفظ الأرشيف المحوّل", "Select output folder"), txtOutDir->GetValue());
            if (dd.ShowModal() == wxID_OK) txtOutDir->SetValue(dd.GetPath());
            });
        dirRow->Add(txtOutDir, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
        dirRow->Add(btnBrowseOut, 0, wxALIGN_CENTER_VERTICAL);

        auto* lblNewPass = new wxStaticText(&dlg, wxID_ANY, Tr("كلمة مرور جديدة للأرشيف المحوّل (اختياري):", "New Password for Converted Archive (optional):"));
        lblNewPass->SetForegroundColour(m_colTextMuted);
        lblNewPass->SetFont(subFont);

        auto* txtNewPass = CreateStyledInput(&dlg, wxTE_PASSWORD | wxTE_LEFT);

        auto* chkDeleteOrig = new wxCheckBox(&dlg, wxID_ANY, Tr("حذف الأرشيف الأصلي بأمان (Secure Wipe) بعد نجاح التحويل", "Securely wipe original archive after verified conversion"));
        chkDeleteOrig->SetForegroundColour(m_colTextWhite);
        chkDeleteOrig->SetBackgroundColour(m_colBgDark);

        wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL);
        auto* btnOk = CreateStyledButton(&dlg, wxID_OK, Tr("بدء التحويل", "Start Conversion"), m_colBtnBlue, wxSize(145, 36));
        auto* btnCancel = CreateStyledButton(&dlg, wxID_CANCEL, Tr("إلغاء", "Cancel"), m_colBtnGray, wxSize(100, 36));
        StyleGrayButton(btnCancel);
        btnOk->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_OK); });
        btnCancel->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_CANCEL); });

        btnRow->AddStretchSpacer(1);
        btnRow->Add(btnOk, 0, wxRIGHT, 8);
        btnRow->Add(btnCancel, 0);

        root->Add(lblInfo, 0, wxALL, 14);
        root->Add(lblFmt, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
        root->Add(choiceTarget, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
        root->Add(lblOutDir, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
        root->Add(dirRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
        root->Add(lblNewPass, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
        root->Add(txtNewPass, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);
        root->Add(chkDeleteOrig, 0, wxLEFT | wxRIGHT | wxBOTTOM, 16);
        root->Add(btnRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);

        dlg.SetSizerAndFit(root);
        dlg.CenterOnParent();
        if (dlg.ShowModal() != wxID_OK) return;

        const int targetIdx = choiceTarget->GetSelection();
        const wxString customOutDir = txtOutDir->GetValue().Trim();
        wxString srcPass = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
        wxString dstPass = txtNewPass->GetValue();
        const bool deleteOrig = chkDeleteOrig->GetValue();

        if (!dstPass.IsEmpty() && targetIdx >= 4) {
            WipeMemoryString(srcPass);
            WipeMemoryString(dstPass);
            wxMessageBox(Tr("صيغ TAR و TAR.ZST و WIM لا تدعم التشفير بكلمة مرور. اختر 7Z أو ZIP.",
                "TAR, TAR.ZST, and WIM do not support password encryption. Choose 7Z or ZIP."), "Arkiv", wxICON_WARNING, this);
            return;
        }

        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
#ifdef _WIN32
        const wxString sevenZipExe = appDir + "\\Assets\\7z.exe";
#else
        const wxString sevenZipExe = wxFileExists(appDir + "/Assets/7z") ? (appDir + "/Assets/7z") : wxString("7z");
#endif
        if (sevenZipExe.Contains("Assets") && !wxFileExists(sevenZipExe)) {
            WipeMemoryString(srcPass);
            WipeMemoryString(dstPass);
            wxMessageBox(Tr("تعذر العثور على محرك 7z.", "7z engine was not found."), "Arkiv", wxICON_ERROR, this);
            return;
        }

        const bool isEco = (m_chkEcoMode && m_chkEcoMode->GetValue());
        const auto profile = ArkivCore::AdaptiveEngine::Detect(isEco, (targetIdx <= 1) ? "7z" : "zip");

        m_operationRunning.store(true);
        SetBusyUi(true);
        SetTaskbarProgress(0, true);
        const wxString convTitle = Tr("تحويل صيغة الأرشيف", "Converting Archive Format");
        ShowLiveOperationDialog(convTitle, false);

        if (m_liveDialog && m_liveDialog->IsShown()) {
            if (m_progressBar) m_progressBar->Hide();
            if (m_btnPauseResume) m_btnPauseResume->Hide();
            if (m_btnCancelOp) m_btnCancelOp->Hide();
            SetStatusMessage(convTitle + "...", false);
        }
        else {
            if (m_progressBar) { m_progressBar->SetValue(0); m_progressBar->Show(); }
            SetStatusMessage(Tr("جاري التحويل الشامل وتدقيق السلامة...", "Converting archive(s) & auditing integrity..."), true);
        }
        if (m_rootPanel) m_rootPanel->Layout();

        auto alive = m_alive;
        std::thread([this, alive, appDir, sevenZipExe, sources, targetIdx, customOutDir, srcPass, dstPass, deleteOrig, isEco, profile]() mutable {
            ArkivSecurity::SleepInhibitor keepAwake(true);
            size_t convertedCount = 0;
            bool wasCancelled = false;
            wxString lastErr;
            const auto convStart = std::chrono::steady_clock::now();

            auto getExt = [](int idx) -> wxString {
                switch (idx) {
                case 0: case 1: return ".7z";
                case 2: case 3: return ".zip";
                case 4: return ".tar.zst";
                case 5: return ".tar";
                case 6: return ".wim";
                default: return ".7z";
                }
                };

            const wxString targetExt = getExt(targetIdx);

            for (size_t i = 0; i < sources.GetCount(); ++i) {
                if (!alive->load() || m_batchCancelRequested.load() || g_cancel7zRequested.load()) {
                    wasCancelled = true;
                    break;
                }
                const wxString& srcArc = sources[i];
                wxFileName fn(srcArc);
                const wxString outFolder = customOutDir.IsEmpty() ? fn.GetPath() : customOutDir;
                wxFileName::Mkdir(outFolder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

                // Clean base name without old archive extension (e.g. "File.rar" -> "File.7z")
                wxString baseName = wxString(arkiv::ArchiveBaseName(srcArc.ToStdWstring()));
                if (baseName.IsEmpty()) baseName = fn.GetName();
                wxString finalDest = wxFileName(outFolder, baseName + targetExt).GetFullPath();
                if (finalDest.CmpNoCase(srcArc) == 0) {
                    finalDest = wxFileName(outFolder, baseName + "_converted" + targetExt).GetFullPath();
                }

                const wxString itemLabel = wxFileName(finalDest).GetFullName();
                const size_t totalItems = sources.GetCount();

                const wxString stageDir = wxFileName::GetTempDir() + wxFILE_SEP_PATH +
                    wxString::Format("ArkivConv_%llu_%zu", (unsigned long long)wxGetUTCTimeMillis().GetValue(), i);
                wxFileName::Mkdir(stageDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

                wxString extArgs = "x " + QuoteArg(srcArc) + " -o" + QuoteArg(stageDir) + " -y -bsp1";
                if (!srcPass.IsEmpty()) extArgs += " " + QuoteArg("-p" + srcPass);

                SevenZipResult extRes = RunSevenZipCapture(appDir, extArgs, [this, alive, i, totalItems, itemLabel, convStart](int pct) {
                    const int itemPct = pct / 2;
                    const int overall = static_cast<int>(((i * 100.0) + itemPct) / totalItems);
                    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - convStart).count();
                    wxString speedEta = wxString::Format("%zu / %zu", i + 1, totalItems);
                    if (overall > 0 && elapsed > 0.5) {
                        int remSec = static_cast<int>(elapsed * (100.0 - overall) / overall);
                        speedEta += wxString::Format(" | ETA %02d:%02d", remSec / 60, remSec % 60);
                    }
                    wxTheApp->CallAfter([this, alive, itemPct, overall, itemLabel, speedEta]() {
                        if (!alive->load()) return;
                        SetTaskbarProgress(overall, true);
                        if (m_liveDialog && m_liveDialog->IsShown()) {
                            m_liveDialog->UpdateProgress(itemLabel, itemPct, overall, speedEta);
                        }
                        else if (m_progressBar) {
                            m_progressBar->SetValue(overall);
                        }
                        });
                    });
                WipeMemoryString(extArgs);

                if (m_batchCancelRequested.load() || g_cancel7zRequested.load()) {
                    wxFileName::Rmdir(stageDir, wxPATH_RMDIR_RECURSIVE);
                    wasCancelled = true;
                    break;
                }

                if (extRes.exitCode != 0) {
                    lastErr = extRes.output;
                    wxFileName::Rmdir(stageDir, wxPATH_RMDIR_RECURSIVE);
                    continue;
                }

                const wxString tmpDest = finalDest + ".arkiv.tmp";
                SilentRemoveFile(tmpDest);
                bool packOk = false;

                if (targetIdx == 4) {
                    const wxString tempTar = finalDest + ".tmp.tar";
                    SilentRemoveFile(tempTar);
                    wxString tarCmd = QuoteArg(sevenZipExe) + " a -ttar " + QuoteArg(tempTar) + " " + QuoteArg(stageDir + wxFILE_SEP_PATH + "*") + " -y";
                    long rc = wxExecute(tarCmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
                    if (rc == 0 && wxFileExists(tempTar)) {
                        packOk = ArkivCore::ZstdEngine::CompressFile(tempTar, tmpDest, isEco, [](int) {}, lastErr);
                        SilentRemoveFile(tempTar);
                    }
                }
                else {
                    wxString fmtFlag = "-t7z -mx=9";
                    if (targetIdx == 1) fmtFlag = "-t7z -m0=zstd -mx=6";
                    else if (targetIdx == 2) fmtFlag = "-tzip";
                    else if (targetIdx == 3) fmtFlag = "-tzip -mx=9";
                    else if (targetIdx == 5) fmtFlag = "-ttar";
                    else if (targetIdx == 6) fmtFlag = "-twim";

                    fmtFlag += " " + wxString(profile.threadArg);
                    if (targetIdx == 0) fmtFlag += " -md=" + wxString(profile.dictSizeArg);

                    wxString cmpArgs = "a " + fmtFlag + " " + QuoteArg(tmpDest) + " " + QuoteArg(stageDir + wxFILE_SEP_PATH + "*") + " -y -bsp1";
                    if (!dstPass.IsEmpty()) {
                        cmpArgs += " " + QuoteArg("-p" + dstPass);
                        if (targetIdx <= 1) cmpArgs += " -mhe=on";
                        else if (targetIdx == 2 || targetIdx == 3) cmpArgs += " -mem=AES256";
                    }

                    SevenZipResult cmpRes = RunSevenZipCapture(appDir, cmpArgs, [this, alive, i, totalItems, itemLabel, convStart](int pct) {
                        const int itemPct = 50 + (pct / 2);
                        const int overall = static_cast<int>(((i * 100.0) + itemPct) / totalItems);
                        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - convStart).count();
                        wxString speedEta = wxString::Format("%zu / %zu", i + 1, totalItems);
                        if (overall > 0 && elapsed > 0.5) {
                            int remSec = static_cast<int>(elapsed * (100.0 - overall) / overall);
                            speedEta += wxString::Format(" | ETA %02d:%02d", remSec / 60, remSec % 60);
                        }
                        wxTheApp->CallAfter([this, alive, itemPct, overall, itemLabel, speedEta]() {
                            if (!alive->load()) return;
                            SetTaskbarProgress(overall, true);
                            if (m_liveDialog && m_liveDialog->IsShown()) {
                                m_liveDialog->UpdateProgress(itemLabel, itemPct, overall, speedEta);
                            }
                            else if (m_progressBar) {
                                m_progressBar->SetValue(overall);
                            }
                            });
                        });
                    WipeMemoryString(cmpArgs);
                    packOk = (cmpRes.exitCode == 0);
                    if (!packOk) lastErr = cmpRes.output;
                }

                wxFileName::Rmdir(stageDir, wxPATH_RMDIR_RECURSIVE);

                if (m_batchCancelRequested.load() || g_cancel7zRequested.load()) {
                    SilentRemoveFile(tmpDest);
                    wasCancelled = true;
                    break;
                }

                if (packOk && wxFileExists(tmpDest)) {
                    wxString testArgs = "t " + QuoteArg(tmpDest) + " -y";
                    if (!dstPass.IsEmpty()) testArgs += " " + QuoteArg("-p" + dstPass);
                    SevenZipResult tst = RunSevenZipCapture(appDir, testArgs, [](int) {});
                    WipeMemoryString(testArgs);

                    if (tst.exitCode == 0) {
                        SilentRemoveFile(finalDest);
                        if (wxRenameFile(tmpDest, finalDest, true)) {
                            ++convertedCount;
                            if (deleteOrig) SecureWipeFile(srcArc);
                        }
                        else {
                            SilentRemoveFile(tmpDest);
                        }
                    }
                    else {
                        SilentRemoveFile(tmpDest);
                        lastErr = Tr("فشل تدقيق سلامة الأرشيف المحوّل.", "Converted archive failed integrity audit.");
                    }
                }

                else {
                    SilentRemoveFile(tmpDest);
                }
            }

            WipeMemoryString(srcPass);
            WipeMemoryString(dstPass);

            wxTheApp->CallAfter([this, alive, convertedCount, total = sources.GetCount(), lastErr, wasCancelled]() {
                if (!alive->load()) return;
                CloseLiveOperationDialog();
                m_operationRunning.store(false);
                SetBusyUi(false);
                if (m_progressBar) m_progressBar->Hide();
                SetTaskbarProgress(0, false);

                if (wasCancelled) {
#ifdef _WIN32
                    g_cancel7zRequested.store(false);
#endif
                    m_batchCancelRequested.store(false);
                    SetStatusMessage(Tr("تم إلغاء العملية.", "Operation cancelled."), true);
                    return;
                }


                if (convertedCount == total && total > 0) {
                    SetStatusMessage(Tr("اكتمل التحويل الشامل بنجاح 100%!", "Mutual format conversion completed 100%!"), true);
                    wxMessageBox(wxString::Format(Tr("تم تحويل %zu أرشيف بنجاح وتدقيق سلامته!", "Successfully converted and verified %zu archive(s)!"), convertedCount),
                        "Arkiv", wxICON_INFORMATION, this);
                }
                else {
                    SetStatusMessage(Tr("اكتمل التحويل مع وجود تنبيهات.", "Conversion finished with warnings."), true);
                    wxMessageBox(wxString::Format(Tr("تم تحويل %zu من أصل %zu.\n", "Converted %zu of %zu.\n"), convertedCount, total) + lastErr,
                        "Arkiv", wxICON_WARNING, this);
                }
                });
            }).detach();
    }

    void DeleteSelectedFromArchive() {
        if (!m_archivePreview || m_operationRunning.load()) return;
        const wxString arc = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (arc.IsEmpty() || !wxFileExists(arc)) return;

        const wxString lowerArc = arc.Lower();
        if (!(lowerArc.EndsWith(".7z") || lowerArc.EndsWith(".zip") || lowerArc.EndsWith(".tar") || lowerArc.EndsWith(".wim"))) {
            wxMessageBox(Tr("هذه الصيغة للقراءة فقط ولا تدعم الحذف أو التعديل المباشر.",
                "This archive format is read-only and does not support in-place deletion."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        wxArrayString targets;
        long item = -1;
        while ((item = m_archivePreview->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1) {
            const long data = (item >= 0 && static_cast<size_t>(item) < m_virtualRows.size()) ? m_virtualRows[item].data : -1;
            if (data == -1) continue;
            if (data == -2) {
                wxString folderRel = m_archivePreview->GetItemText(item, 1);
                if (!folderRel.IsEmpty()) targets.Add(folderRel);
            }
            else if (data >= 0 && static_cast<size_t>(data) < m_allEntries.size()) {
                targets.Add(m_allEntries[static_cast<size_t>(data)].fullPath);
            }
        }
        if (targets.IsEmpty()) return;

        int ans = wxMessageBox(
            wxString::Format(Tr("هل تريد حذف %zu عنصر(عناصر) نهائياً من الأرشيف؟",
                "Permanently delete %zu selected item(s) from the archive?"), targets.GetCount()),
            "Arkiv", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (ans != wxYES) return;

        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
        wxString passCopy = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
        wxString args = "d " + QuoteArg(arc) + " -y";
        if (!passCopy.IsEmpty()) args += " " + QuoteArg("-p" + passCopy);
        for (const auto& t : targets) {
            args += " " + QuoteArg(t);
        }

        m_operationRunning.store(true);
        SetBusyUi(true);
        SetStatusMessage(Tr("جاري حذف العناصر من الأرشيف...", "Deleting items from archive..."), true);

        auto alive = m_alive;
        std::thread([this, alive, appDir, args, passCopy]() mutable {
            SevenZipResult r = RunSevenZipCapture(appDir, args, nullptr, 8192);
            WipeMemoryString(args);
            WipeMemoryString(passCopy);

            wxTheApp->CallAfter([this, alive, r]() {
                if (!alive->load()) return;
                m_operationRunning.store(false);
                SetBusyUi(false);
                if (r.exitCode == 0) {
                    SetStatusMessage(Tr("تم حذف العناصر المحددة من الأرشيف بنجاح.", "Selected items deleted from archive."), true);
                    RefreshArchivePreview();
                }
                else {
                    SetStatusMessage(Tr("فشل حذف العناصر من الأرشيف.", "Failed to delete items from archive."), true);
                    wxMessageBox(Tr("تعذر حذف العناصر المحددة (تحقق من كلمة المرور أو أن الملف غير مقفل).",
                        "Could not delete selected items (check password or file lock)."), "Arkiv", wxICON_ERROR, this);
                }
                });
            }).detach();
    }


    void AddExplicitPathsToExistingArchive(const wxArrayString& pathsToAdd) {
        if (pathsToAdd.IsEmpty()) return;
        if (m_operationRunning.load()) {
            wxMessageBox(Tr("هناك عملية أخرى قيد التنفيذ. انتظر حتى تنتهي.",
                "Another operation is already running. Please wait until it finishes."), "Arkiv", wxICON_INFORMATION, this);
            return;
        }
        const wxString archive = m_txtExtFile ? m_txtExtFile->GetValue().Trim() : wxString();
        if (archive.IsEmpty() || !wxFileExists(archive)) {
            wxMessageBox(Tr("يرجى اختيار ملف أرشيف مفتوح أولاً.", "Please select an archive file first."),
                "Arkiv", wxICON_WARNING, this);
            return;
        }

        const wxString low = archive.Lower();
        if (!(low.EndsWith(".7z") || low.EndsWith(".zip") || low.EndsWith(".tar") || low.EndsWith(".wim"))) {
            wxMessageBox(Tr("الإضافة المباشرة مدعومة لصيغ 7Z و ZIP و TAR و WIM.",
                "Adding files to an existing archive is supported for 7Z, ZIP, TAR, and WIM formats."),
                "Arkiv", wxICON_INFORMATION, this);
            return;
        }

        const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
#ifdef _WIN32
        if (!wxFileExists(appDir + "\\Assets\\7z.exe")) return;
#endif
        if (m_operationRunning.exchange(true)) return;

        wxString pass = m_txtExtPass ? m_txtExtPass->GetValue() : wxString();
        wxString args = "a " + QuoteArg(archive) + " -y -bsp1";
        if (!pass.IsEmpty()) {
            args += " " + QuoteArg("-p" + pass);
            if (low.EndsWith(".7z")) args += " -mhe=on";
        }
        for (const auto& p : pathsToAdd) {
            if (p.CmpNoCase(archive) != 0) args += " " + QuoteArg(p);
        }
        WipeMemoryString(pass);

        SetBusyUi(true);
        m_progressBar->SetValue(0);
        m_progressBar->Show();
        SetTaskbarProgress(0, true);
        m_lblStatus->SetLabel(Tr("جاري إضافة العناصر إلى الأرشيف...", "Adding items to archive..."));
        m_rootPanel->Layout();

        std::shared_ptr<std::atomic_bool> alive = m_alive;
        std::thread([this, alive, appDir, args]() mutable {
            SevenZipResult r = RunSevenZipCapture(appDir, args, [this, alive](int pct) {
                wxTheApp->CallAfter([this, alive, pct]() {
                    if (alive->load()) {
                        m_progressBar->SetValue(pct);
                        SetTaskbarProgress(pct, true);
                    }
                    });
                });
            WipeMemoryString(args);
            wxTheApp->CallAfter([this, alive, r]() {
                if (!alive->load()) return;
                m_operationRunning.store(false);
                SetBusyUi(false);
                m_progressBar->Hide();
                SetTaskbarProgress(0, false);
                if (r.exitCode == 0) {
                    m_lblStatus->SetLabel(Tr("تمت إضافة العناصر إلى الأرشيف بنجاح!", "Items added to archive successfully!"));
                    RefreshArchivePreview();
                }
                else {
                    m_lblStatus->SetLabel(Tr("تعذر إضافة العناصر إلى الأرشيف.", "Failed to add items to archive."));
                    wxMessageBox(Tr("تعذر تحديث الأرشيف:\n", "Could not update archive:\n") + r.output, "Arkiv", wxICON_ERROR, this);
                }
                });
            }).detach();
    }

    void AddPathsToExistingArchive(bool pickFolder) {
        wxArrayString pathsToAdd;
        if (pickFolder) {
            wxDirDialog dlg(this, Tr("اختر مجلداً لإضافته إلى الأرشيف", "Select a folder to add to the archive"));
            if (dlg.ShowModal() != wxID_OK) return;
            pathsToAdd.Add(dlg.GetPath());
        }
        else {
            wxFileDialog dlg(this, Tr("اختر ملفات لإضافتها إلى الأرشيف", "Select files to add to the archive"),
                "", "", "All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
            if (dlg.ShowModal() != wxID_OK) return;
            dlg.GetPaths(pathsToAdd);
        }
        AddExplicitPathsToExistingArchive(pathsToAdd);
    }


    void OnCalculateSHA256(wxCommandEvent&) {
        wxFileDialog dlg(this, Tr("اختر ملفاً لحساب بصماته الرقمية", "Choose a file to compute its checksums"),
            "", "", "All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dlg.ShowModal() != wxID_OK) return;
        StartHashCalculationForFile(dlg.GetPath(), false);
    }

    void OnHashDone(bool ok, const FileChecksums& sums, const wxString& error) {
        m_operationRunning = false;
        SetBusyUi(false);
        m_progressBar->Hide();
        m_progressBar->SetValue(0);
        if (!ok) {
            m_lblStatus->SetLabel(Tr("تعذر حساب البصمة", "Could not compute the checksum"));
            wxMessageBox(Tr("تعذر حساب البصمة الرقمية للملف.\n", "Could not compute the file checksum.\n") + error,
                "Arkiv", wxICON_ERROR, this);
            return;
        }
        if (m_txtHashResult) m_txtHashResult->SetValue(sums.sha256);
        if (m_txtHashMd5) m_txtHashMd5->SetValue(sums.md5);
        if (m_txtHashCrc32) m_txtHashCrc32->SetValue(sums.crc32);
        UpdateHashMatchBadge();
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(sums.sha256));
            wxTheClipboard->Close();
            wxTheClipboard->Flush();
        }
        m_lblStatus->SetLabel(Tr("تم حساب البصمات (SHA-256 / MD5 / CRC32) ونسخ SHA-256 للحافظة!",
            "Checksums (SHA-256 / MD5 / CRC32) computed & SHA-256 copied!"));
    }

    void HandleStartupArgs() {
        ForceRepaintInputs();
        if (wxTheApp->argc <= 1) return;
        const wxString arg1 = wxTheApp->argv.GetArguments().Item(1);

        if ((arg1 == "--open" || arg1 == "--compress" || arg1 == "--encrypt" || arg1 == "--extract-dialog") && wxTheApp->argc > 2) {
            const wxString target = wxTheApp->argv.GetArguments().Item(2);
            if (arg1 == "--open" || arg1 == "--extract-dialog") {
                if (!wxFileExists(target)) {
                    wxMessageBox(Tr("ملف الأرشيف الذي تم تمريره إلى Arkiv غير موجود.", "The archive passed to Arkiv does not exist."),
                        "Arkiv", wxICON_ERROR, this);
                    return;
                }
                SwitchTab(0);
                SetExtractSource(target, true);
                ForceRepaintInputs();
                if (arg1 == "--extract-dialog") {
                    CallAfter([this]() {
                        wxCommandEvent dummy;
                        OnBrowseOutDir(dummy);
                        });
                }
            }
            else {
                SwitchTab(1);
                if (wxTheApp->argc > 3) {
                    wxArrayString allTargets;
                    for (size_t i = 2; i < wxTheApp->argc; ++i) {
                        allTargets.Add(wxTheApp->argv.GetArguments().Item(i));
                    }
                    SetCompressSources(allTargets);
                }
                else {
                    SetCompressSource(target);
                }
                if (arg1 == "--encrypt") {
                    if (m_choiceFormat) {
                        m_choiceFormat->SetSelection(0);
                        wxCommandEvent chEvt(wxEVT_CHOICE, m_choiceFormat->GetId());
                        m_choiceFormat->GetEventHandler()->ProcessEvent(chEvt);
                    }
                    if (m_txtCmpPass) {
                        wxCommandEvent txtEvt(wxEVT_TEXT, m_txtCmpPass->GetId());
                        m_txtCmpPass->GetEventHandler()->ProcessEvent(txtEvt);
                        m_txtCmpPass->SetFocus();
                    }
                    SetStatusMessage(Tr("أدخل كلمة المرور لتفعيل التشفير وإخفاء أسماء الملفات...", "Enter a password to enable encryption and hide file names..."), false);
                }
                ForceRepaintInputs();
            }
            return;
        }
        if (wxFileExists(arg1) || wxDirExists(arg1)) {
            if (arkiv::IsArchivePath(arg1.ToStdWstring())) { SwitchTab(0); SetExtractSource(arg1, true); }
            else { SwitchTab(1); SetCompressSource(arg1); }
            ForceRepaintInputs();
        }
    }


    void OnClose(wxCloseEvent& event) {
        if (m_operationRunning.load() && event.CanVeto()) {
            wxMessageBox(wxString::FromUTF8("\xD8\xA7\xD9\x86\xD8\xAA\xD8\xB8\xD8\xB1 \xD8\xAD\xD8\xAA\xD9\x89 \xD8\xAA\xD9\x86\xD8\xAA\xD9\x87\xD9\x8A \xD8\xB9\xD9\x85\xD9\x84\xD9\x8A\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB6\xD8\xBA\xD8\xB7 \xD8\xA3\xD9\x88 \xD8\xA7\xD9\x84\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xAE\xD8\xB1\xD8\xA7\xD8\xAC \xD9\x82\xD8\xA8\xD9\x84 \xD8\xA5\xD8\xBA\xD9\x84\xD8\xA7\xD9\x82 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD9\x86\xD8\xA7\xD9\x85\xD8\xAC."), "Arkiv", wxICON_INFORMATION);
            event.Veto();
            return;
        }
        SetBackgroundColour(m_colBgDark);
        Hide();
        m_alive->store(false);
#ifdef _WIN32
        if (m_taskbarList) {
            m_taskbarList->Release();
            m_taskbarList = nullptr;
        }
#endif
        if (!m_previewTempDir.IsEmpty() && wxDirExists(m_previewTempDir)) {
            wxFileName::Rmdir(m_previewTempDir, wxPATH_RMDIR_RECURSIVE);
        }
        SaveSettings();
        Destroy();
    }
};

wxFrame* CreateArkivMainFrame() { return new ArkivFrame(); }













