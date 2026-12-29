// ArkivShell.cpp - Windows 11 (modern) context-menu handler for Arkiv.
//
// Registered through the sparse package (AppxManifest.xml). The root "Arkiv" entry has a
// sub-menu:  Open archive / Extract here / Extract to "<name>\" / Add to archive...
//
// Behaviour carried over from the Arkiva build:
//  * The menu is hidden for anything that is not an archive (files and folders alike).
//  * "Extract here" and "Extract to" run immediately - Arkiv.exe shows only a small
//    progress window, not the main interface.
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "ArkivFormats.h"

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")

// Unique CLSID of the Arkiv shell extension (must match AppxManifest.xml).
static const GUID CLSID_ArkivShell =
{ 0x8a4e91c2, 0x3b7d, 0x4f1a,{ 0x9c, 0x52, 0x71, 0x8e, 0x44, 0xd0, 0x19, 0xab } };

// true  : the whole Arkiv menu is hidden for non-archive files and folders (verified behaviour).
// false : non-archives still get "Add to archive..." / "Quick compress (.7z)".
static constexpr bool kHideMenuForNonArchives = false;

HINSTANCE g_hInst = nullptr;
long g_cDllRef = 0;

static std::wstring GetExeDirectory() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(g_hInst, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    return path;
}

static int GetLanguageIndex() {
    wchar_t appData[MAX_PATH] = {};
    std::wstring cfgPath;
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH) > 0) {
        cfgPath = std::wstring(appData) + L"\\Arkiv\\lang.cfg";
    }
    else {
        cfgPath = GetExeDirectory() + L"\\lang.cfg";
    }

    HANDLE hFile = CreateFileW(cfgPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        char buf[16]{};
        DWORD read = 0;
        int idx = 0;
        if (ReadFile(hFile, buf, 15, &read, nullptr) && read > 0) {
            int parsed = atoi(buf);
            if (parsed >= 0 && parsed <= 13) idx = parsed;
        }
        CloseHandle(hFile);
        return idx;
    }

    DWORD regVal = 0, sz = sizeof(regVal);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Arkiv", L"LangIndex", RRF_RT_REG_DWORD, nullptr, &regVal, &sz) == ERROR_SUCCESS) {
        if (regVal <= 13) return (int)regVal;
    }
    return 0;
}


static bool GetItemPath(IShellItemArray* items, DWORD index, std::wstring& out) {
    if (!items) return false;
    IShellItem* psi = nullptr;
    if (FAILED(items->GetItemAt(index, &psi)) || !psi) return false;
    LPWSTR psz = nullptr;
    bool ok = false;
    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
        out = psz;
        CoTaskMemFree(psz);
        ok = true;
    }
    psi->Release();
    return ok;
}

// True only when at least one item is selected and every selected item is an archive file.
static bool AllItemsAreArchives(IShellItemArray* items) {
    if (!items) return false;
    DWORD count = 0;
    if (FAILED(items->GetCount(&count)) || count == 0) return false;
    for (DWORD i = 0; i < count; ++i) {
        std::wstring path;
        if (!GetItemPath(items, i, path)) return false;
        const DWORD attrs = GetFileAttributesW(path.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) return false;
        if (!arkiv::IsArchivePath(path)) return false;
    }
    return true;
}

static std::wstring QuoteArg(const std::wstring& s) { return L"\"" + s + L"\""; }

static void LaunchArkiv(const std::wstring& flag, const std::wstring& path) {
    const std::wstring dir = GetExeDirectory();
    const std::wstring exe = dir + L"\\Arkiv.exe";
    const std::wstring params = flag + L" " + QuoteArg(path);
    ShellExecuteW(nullptr, L"open", exe.c_str(), params.c_str(), dir.c_str(), SW_SHOWNORMAL);
}

static void LaunchArkivMulti(const std::wstring& flag, IShellItemArray* items) {
    DWORD count = 0;
    if (!items || FAILED(items->GetCount(&count)) || count == 0) return;
    const std::wstring dir = GetExeDirectory();
    const std::wstring exe = dir + L"\\Arkiv.exe";
    std::wstring params = flag;
    for (DWORD i = 0; i < count; ++i) {
        std::wstring p;
        if (GetItemPath(items, i, p)) params += L" " + QuoteArg(p);
    }
    ShellExecuteW(nullptr, L"open", exe.c_str(), params.c_str(), dir.c_str(), SW_SHOWNORMAL);
}

enum class SubKind { Open, ExtractHere, ExtractTo, Add, QuickCompress7z, QuickCompressZip };

class ArkivSubCommand : public IExplorerCommand {
public:
    explicit ArkivSubCommand(SubKind kind) : m_ref(1), m_kind(kind) { InterlockedIncrement(&g_cDllRef); }
    ~ArkivSubCommand() { InterlockedDecrement(&g_cDllRef); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        static const QITAB qit[] = { QITABENT(ArkivSubCommand, IExplorerCommand),{ 0 } };
        return QISearch(this, qit, riid, ppv);
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    IFACEMETHODIMP_(ULONG) Release() override {
        long c = InterlockedDecrement(&m_ref);
        if (!c) delete this;
        return c;
    }

    IFACEMETHODIMP GetTitle(IShellItemArray* items, LPWSTR* ppszName) override {
        int idx = GetLanguageIndex();
        if (idx < 0 || idx > 13) idx = 0;

        static const wchar_t* kOpen[14] = {
            L"\u0641\u062A\u062D \u0627\u0644\u0623\u0631\u0634\u064A\u0641",
            L"Open archive",
            L"Ouvrir l'archive",
            L"Abrir archivo",
            L"Archiv \u00F6ffnen",
            L"Ar\u015Fivi a\u00E7",
            L"\u041E\u0442\u043A\u0440\u044B\u0442\u044C \u0430\u0440\u0445\u0438\u0432",
            L"\u6253\u5F00\u538B\u7F29\u5305",
            L"Abrir arquivo",
            L"Apri archivio",
            L"\u30A2\u30FC\u30AB\u30A4\u30D6\u3092\u958B\u304F",
            L"\uC544\uCE74\uC774\uBE0C \uC5F4\uAE30",
            L"\u0906\u0930\u094D\u0915\u093E\u0907\u0935 \u0916\u094B\u0932\u0947\u0902",
            L"Buka arsip"
        };

        static const wchar_t* kExtractHere[14] = {
            L"\u0627\u0633\u062A\u062E\u0631\u0627\u062C \u0647\u0646\u0627",
            L"Extract here",
            L"Extraire ici",
            L"Extraer aqu\u00ED",
            L"Hier entpacken",
            L"Buraya \u00E7\u0131kart",
            L"\u0418\u0437\u0432\u043B\u0435\u0447\u044C \u0441\u044E\u0434\u0430",
            L"\u89E3\u538B\u5230\u5F53\u524D\u6587\u4EF6\u5939",
            L"Extrair aqui",
            L"Estrai qui",
            L"\u3053\u3053\u306B\u5C55\u958B",
            L"\uC5EC\uAE30\uC5D0 \uC555\uCD95 \uD480\uAE30",
            L"\u092F\u0939\u093E\u0901 \u0928\u093F\u0915\u093E\u0932\u0947\u0902",
            L"Ekstrak di sini"
        };

        static const wchar_t* kExtractToPrefix[14] = {
            L"\u0627\u0633\u062A\u062E\u0631\u0627\u062C \u0625\u0644\u0649 \"",
            L"Extract to \"",
            L"Extraire vers \"",
            L"Extraer en \"",
            L"Entpacken nach \"",
            L"\u015Euraya \u00E7\u0131kart: \"",
            L"\u0418\u0437\u0432\u043B\u0435\u0447\u044C \u0432 \"",
            L"\u89E3\u538B\u5230 \"",
            L"Extrair para \"",
            L"Estrai in \"",
            L"\u5C55\u958B\u5148: \"",
            L"\uC555\uCD95 \uD480\uAE30: \"",
            L"\u092F\u0939\u093E\u0901 \u0928\u093F\u0915\u093E\u0932\u0947\u0902: \"",
            L"Ekstrak ke \""
        };

        static const wchar_t* kExtractSeparate[14] = {
            L"\u0627\u0633\u062A\u062E\u0631\u0627\u062C \u0625\u0644\u0649 \u0645\u062C\u0644\u062F\u0627\u062A \u0645\u0646\u0641\u0635\u0644\u0629",
            L"Extract to separate folders",
            L"Extraire vers des dossiers s\u00E9par\u00E9s",
            L"Extraer en carpetas separadas",
            L"In getrennte Ordner entpacken",
            L"Ayr\u0131 klas\u00F6rlere \u00E7\u0131kart",
            L"\u0418\u0437\u0432\u043B\u0435\u0447\u044C \u0432 \u043E\u0442\u0434\u0435\u043B\u044C\u043D\u044B\u0435 \u043F\u0430\u043F\u043A\u0438",
            L"\u89E3\u538B\u5230\u5355\u72EC\u6587\u4EF6\u5939",
            L"Extrair para pastas separadas",
            L"Estrai in cartelle separate",
            L"\u5225\u3005\u306E\u30D5\u30A9\u30EB\u30C0\u306B\u5C55\u958B",
            L"\uAC1C\uBCC4 \uD3F4\uB354\uC5D0 \uC555\uCD95 \uD480\uAE30",
            L"\u0905\u0932\u0917 \u092B\u093C\u094B\u0932\u094D\u0921\u0930 \u092E\u0947\u0902 \u0928\u093F\u0915\u093E\u0932\u0947\u0902",
            L"Ekstrak ke folder terpisah"
        };

        static const wchar_t* kAdd[14] = {
            L"\u0625\u0636\u0627\u0641\u0629 \u0625\u0644\u0649 \u0627\u0644\u0623\u0631\u0634\u064A\u0641...",
            L"Add to archive...",
            L"Ajouter \u00E0 l'archive...",
            L"A\u00F1adir al archivo...",
            L"Zum Archiv hinzuf\u00FCgen...",
            L"Ar\u015Five ekle...",
            L"\u0414\u043E\u0431\u0430\u0432\u0438\u0442\u044C \u0432 \u0430\u0440\u0445\u0438\u0432...",
            L"\u6DFB\u52A0\u5230\u538B\u7F29\u5305...",
            L"Adicionar ao arquivo...",
            L"Aggiungi all'archivio...",
            L"\u30A2\u30FC\u30AB\u30A4\u30D6\u306B\u8FFD\u52A0...",
            L"\uC544\uCE74\uC774\uBE0C\uC5D0 \uCD94\uAC00...",
            L"\u0906\u0930\u094D\u0915\u093E\u0907\u0935 \u092E\u0947\u0902 \u091C\u094B\u0921\u093C\u0947\u0902...",
            L"Tambahkan ke arsip..."
        };

        static const wchar_t* kQuickCompress[14] = {
            L"\u0636\u063A\u0637 \u0633\u0631\u064A\u0639 (.7z)",
            L"Quick compress (.7z)",
            L"Compression rapide (.7z)",
            L"Compresi\u00F3n r\u00E1pida (.7z)",
            L"Schnellkomprimierung (.7z)",
            L"H\u0131zl\u0131 s\u0131k\u0131\u015Ft\u0131r (.7z)",
            L"\u0411\u044B\u0441\u0442\u0440\u043E\u0435 \u0441\u0436\u0430\u0442\u0438\u0435 (.7z)",
            L"\u5FEB\u901F\u538B\u7F29 (.7z)",
            L"Compacta\u00E7\u00E3o r\u00E1pida (.7z)",
            L"Compressione rapida (.7z)",
            L"\u30AF\u30A4\u30C3\u30AF\u5727\u7E2E (.7z)",
            L"\uBE60\uB978 \uC555\uCD95 (.7z)",
            L"\u0924\u094D\u0935\u0930\u093F\u0924 \u0938\u0902\u0915\u0941\u091A\u0928 (.7z)",
            L"Kompres cepat (.7z)"
        };

        static const wchar_t* kQuickCompressZip[14] = {
            L"\u0636\u063A\u0637 \u0633\u0631\u064A\u0639 (.zip)",
            L"Quick compress (.zip)",
            L"Compression rapide (.zip)",
            L"Compresi\u00F3n r\u00E1pida (.zip)",
            L"Schnellkomprimierung (.zip)",
            L"H\u0131zl\u0131 s\u0131k\u0131\u015Ft\u0131r (.zip)",
            L"\u0411\u044B\u0441\u0442\u0440\u043E\u0435 \u0441\u0436\u0430\u0442\u0438\u0435 (.zip)",
            L"\u5FEB\u901F\u538B\u7F29 (.zip)",
            L"Compacta\u00E7\u00E3o r\u00E1pida (.zip)",
            L"Compressione rapida (.zip)",
            L"\u30AF\u30A4\u30C3\u30AF\u5727\u7E2E (.zip)",
            L"\uBE60\uB978 \uC555\uCD95 (.zip)",
            L"\u0924\u094D\u0935\u0930\u093F\u0924 \u0938\u0902\u0915\u0941\u091A\u0928 (.zip)",
            L"Kompres cepat (.zip)"
        };

        std::wstring title;
        switch (m_kind) {
        case SubKind::Open:
            title = kOpen[idx];
            break;
        case SubKind::ExtractHere:
            title = kExtractHere[idx];
            break;
        case SubKind::ExtractTo: {
            std::wstring path;
            DWORD count = 0;
            if (items) items->GetCount(&count);
            if (count == 1 && GetItemPath(items, 0, path)) {
                title = std::wstring(kExtractToPrefix[idx]) + L"\u200E" + arkiv::ArchiveBaseName(path) + L"\u200E\"";
            }
            else {
                title = kExtractSeparate[idx];
            }
            break;
        }
        case SubKind::Add:
            title = kAdd[idx];
            break;
        case SubKind::QuickCompress7z:
            title = kQuickCompress[idx];
            break;
        case SubKind::QuickCompressZip:
            title = kQuickCompressZip[idx];
            break;
        }
        return SHStrDupW(title.c_str(), ppszName);
}


    IFACEMETHODIMP GetIcon(IShellItemArray*, LPWSTR* ppszIcon) override {
        const std::wstring ico = GetExeDirectory() + L"\\Arkiv.exe,0";
        return SHStrDupW(ico.c_str(), ppszIcon);
    }
    IFACEMETHODIMP GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip) override {
        *ppszInfotip = nullptr; return E_NOTIMPL;
    }
    IFACEMETHODIMP GetCanonicalName(GUID* pguidCommandName) override {
        *pguidCommandName = GUID_NULL; return E_NOTIMPL;
    }
    IFACEMETHODIMP GetState(IShellItemArray*, BOOL, EXPCMDSTATE* pCmdState) override {
        *pCmdState = ECS_ENABLED; return S_OK;
    }
    IFACEMETHODIMP Invoke(IShellItemArray* items, IBindCtx*) override {
        if (!items) return E_INVALIDARG;
        DWORD count = 0;
        items->GetCount(&count);
        if (count == 0) return S_OK;

        switch (m_kind) {
        case SubKind::ExtractHere:
        case SubKind::ExtractTo: {
            // One Arkiv.exe per selected archive; each extracts immediately.
            const wchar_t* flag = (m_kind == SubKind::ExtractHere) ? L"--extract-here" : L"--extract";
            for (DWORD i = 0; i < count; ++i) {
                std::wstring path;
                if (GetItemPath(items, i, path)) LaunchArkiv(flag, path);
            }
            break;
        }
        default: {
            const wchar_t* flag = L"--open";
            if (m_kind == SubKind::Add) flag = L"--compress";
            else if (m_kind == SubKind::QuickCompress7z) flag = L"--quick-7z";
            else if (m_kind == SubKind::QuickCompressZip) flag = L"--quick-zip";
            LaunchArkivMulti(flag, items);
            break;
        }
        }
        return S_OK;
    }

    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* pFlags) override {
        *pFlags = ECF_DEFAULT; return S_OK;
    }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** ppEnum) override {
        *ppEnum = nullptr; return E_NOTIMPL;
    }

private:
    long m_ref;
    SubKind m_kind;
};


class ArkivEnumCommands : public IEnumExplorerCommand {
public:
    explicit ArkivEnumCommands(std::vector<IExplorerCommand*> cmds)
        : m_ref(1), m_index(0), m_cmds(std::move(cmds)) {
        InterlockedIncrement(&g_cDllRef);
    }
    ~ArkivEnumCommands() {
        for (auto* c : m_cmds) if (c) c->Release();
        InterlockedDecrement(&g_cDllRef);
    }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        static const QITAB qit[] = { QITABENT(ArkivEnumCommands, IEnumExplorerCommand), { 0 } };
        return QISearch(this, qit, riid, ppv);
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    IFACEMETHODIMP_(ULONG) Release() override {
        long c = InterlockedDecrement(&m_ref);
        if (!c) delete this;
        return c;
    }

    IFACEMETHODIMP Next(ULONG celt, IExplorerCommand** pUICommand, ULONG* pceltFetched) override {
        ULONG fetched = 0;
        while (fetched < celt && m_index < m_cmds.size()) {
            m_cmds[m_index]->AddRef();
            pUICommand[fetched++] = m_cmds[m_index++];
        }
        if (pceltFetched) *pceltFetched = fetched;
        return (fetched == celt) ? S_OK : S_FALSE;
    }
    IFACEMETHODIMP Skip(ULONG celt) override {
        m_index += celt;
        return (m_index <= m_cmds.size()) ? S_OK : S_FALSE;
    }
    IFACEMETHODIMP Reset() override { m_index = 0; return S_OK; }
    IFACEMETHODIMP Clone(IEnumExplorerCommand** ppEnum) override {
        *ppEnum = nullptr; return E_NOTIMPL;
    }

private:
    long m_ref;
    size_t m_index;
    std::vector<IExplorerCommand*> m_cmds;
};

class ArkivRootCommand : public IExplorerCommand {
public:
    ArkivRootCommand() : m_ref(1) { InterlockedIncrement(&g_cDllRef); }
    ~ArkivRootCommand() { InterlockedDecrement(&g_cDllRef); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        static const QITAB qit[] = { QITABENT(ArkivRootCommand, IExplorerCommand),{ 0 } };
        return QISearch(this, qit, riid, ppv);
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    IFACEMETHODIMP_(ULONG) Release() override {
        long c = InterlockedDecrement(&m_ref);
        if (!c) delete this;
        return c;
    }

    IFACEMETHODIMP GetTitle(IShellItemArray*, LPWSTR* ppszName) override {
        return SHStrDupW(L"Arkiv", ppszName);
    }
    IFACEMETHODIMP GetIcon(IShellItemArray*, LPWSTR* ppszIcon) override {
        const std::wstring ico = GetExeDirectory() + L"\\Arkiv.exe,0";
        return SHStrDupW(ico.c_str(), ppszIcon);
    }
    IFACEMETHODIMP GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip) override {
        *ppszInfotip = nullptr; return E_NOTIMPL;
    }
    IFACEMETHODIMP GetCanonicalName(GUID* pguidCommandName) override {
        *pguidCommandName = CLSID_ArkivShell; return S_OK;
    }
    IFACEMETHODIMP GetState(IShellItemArray* items, BOOL, EXPCMDSTATE* pCmdState) override {
        m_isArchive = AllItemsAreArchives(items);
        // Hidden (not just greyed out) for non-archive files and folders.
        *pCmdState = (kHideMenuForNonArchives && !m_isArchive) ? ECS_HIDDEN : ECS_ENABLED;
        return S_OK;
    }
    IFACEMETHODIMP Invoke(IShellItemArray*, IBindCtx*) override { return E_NOTIMPL; }
    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* pFlags) override {
        *pFlags = ECF_HASSUBCOMMANDS; return S_OK;
    }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** ppEnum) override {
        *ppEnum = nullptr;
        std::vector<IExplorerCommand*> sub;
        auto add = [&sub](SubKind kind) {
            if (auto* cmd = new (std::nothrow) ArkivSubCommand(kind)) sub.push_back(cmd);
            };
        if (m_isArchive) {
            add(SubKind::Open);
            add(SubKind::ExtractHere);
            add(SubKind::ExtractTo);
            add(SubKind::Add);
        }
        else {
            add(SubKind::Add);
            add(SubKind::QuickCompress7z);
            add(SubKind::QuickCompressZip);
        }
        *ppEnum = new (std::nothrow) ArkivEnumCommands(std::move(sub));
        return *ppEnum ? S_OK : E_OUTOFMEMORY;
    }

private:
    long m_ref;
    bool m_isArchive = false;
};

class ArkivClassFactory : public IClassFactory {
public:
    ArkivClassFactory() : m_ref(1) { InterlockedIncrement(&g_cDllRef); }
    ~ArkivClassFactory() { InterlockedDecrement(&g_cDllRef); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        static const QITAB qit[] = { QITABENT(ArkivClassFactory, IClassFactory), { 0 } };
        return QISearch(this, qit, riid, ppv);
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    IFACEMETHODIMP_(ULONG) Release() override {
        long c = InterlockedDecrement(&m_ref);
        if (!c) delete this;
        return c;
    }
    IFACEMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override {
        if (pUnkOuter) return CLASS_E_NOAGGREGATION;
        ArkivRootCommand* cmd = new (std::nothrow) ArkivRootCommand();
        if (!cmd) return E_OUTOFMEMORY;
        HRESULT hr = cmd->QueryInterface(riid, ppv);
        cmd->Release();
        return hr;
    }
    IFACEMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) InterlockedIncrement(&g_cDllRef);
        else InterlockedDecrement(&g_cDllRef);
        return S_OK;
    }
private:
    long m_ref;
};

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInst = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!IsEqualCLSID(rclsid, CLSID_ArkivShell)) return CLASS_E_CLASSNOTAVAILABLE;
    ArkivClassFactory* cf = new (std::nothrow) ArkivClassFactory();
    if (!cf) return E_OUTOFMEMORY;
    HRESULT hr = cf->QueryInterface(riid, ppv);
    cf->Release();
    return hr;
}

STDAPI DllCanUnloadNow() {
    return (g_cDllRef == 0) ? S_OK : S_FALSE;
}

