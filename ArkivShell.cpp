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
        char ch = '0';
        DWORD read = 0;
        int idx = 0;
        if (ReadFile(hFile, &ch, 1, &read, nullptr) && read == 1 && ch >= '0' && ch <= '7') {
            idx = ch - '0';
        }
        CloseHandle(hFile);
        return idx;
    }

    DWORD regVal = 0, sz = sizeof(regVal);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Arkiv", L"LangIndex", RRF_RT_REG_DWORD, nullptr, &regVal, &sz) == ERROR_SUCCESS) {
        if (regVal <= 7) return (int)regVal;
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

enum class SubKind { Open, ExtractHere, ExtractTo, Add, QuickCompress };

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
        if (idx < 0 || idx > 7) idx = 0;

        static const wchar_t* kOpen[8] = {
            L"فتح الأرشيف",
            L"Open archive",
            L"Ouvrir l'archive",
            L"Abrir archivo",
            L"Archiv öffnen",
            L"Arşivi aç",
            L"Открыть архив",
            L"打开压缩包"
        };

        static const wchar_t* kExtractHere[8] = {
            L"استخراج هنا",
            L"Extract here",
            L"Extraire ici",
            L"Extraer aquí",
            L"Hier entpacken",
            L"Buraya çıkart",
            L"Извлечь сюда",
            L"解压到当前文件夹"
        };

        static const wchar_t* kExtractToPrefix[8] = {
            L"استخراج إلى \"",
            L"Extract to \"",
            L"Extraire vers \"",
            L"Extraer en \"",
            L"Entpacken nach \"",
            L"Şuraya çıkart: \"",
            L"Извлечь в \"",
            L"解压到 \""
        };

        static const wchar_t* kExtractSeparate[8] = {
            L"استخراج إلى مجلدات منفصلة",
            L"Extract to separate folders",
            L"Extraire vers des dossiers séparés",
            L"Extraer en carpetas separadas",
            L"In getrennte Ordner entpacken",
            L"Ayrı klasörlere çıkart",
            L"Извлечь в отдельные папки",
            L"解压到单独文件夹"
        };

        static const wchar_t* kAdd[8] = {
            L"إضافة إلى الأرشيف...",
            L"Add to archive...",
            L"Ajouter à l'archive...",
            L"Añadir al archivo...",
            L"Zum Archiv hinzufügen...",
            L"Arşive ekle...",
            L"Добавить в архив...",
            L"添加到压缩包..."
        };

        static const wchar_t* kQuickCompress[8] = {
            L"ضغط سريع (.7z)",
            L"Quick compress (.7z)",
            L"Compression rapide (.7z)",
            L"Compresión rápida (.7z)",
            L"Schnellkomprimierung (.7z)",
            L"Hızlı sıkıştır (.7z)",
            L"Быстрое сжатие (.7z)",
            L"快速压缩 (.7z)"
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
                title = std::wstring(kExtractToPrefix[idx]) + arkiv::ArchiveBaseName(path) + L"\\\"";
            }
            else {
                title = kExtractSeparate[idx];
            }
            break;
        }
        case SubKind::Add:
            title = kAdd[idx];
            break;
        case SubKind::QuickCompress:
            title = kQuickCompress[idx];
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
            else if (m_kind == SubKind::QuickCompress) flag = L"--quick-compress";
            std::wstring path;
            if (GetItemPath(items, 0, path)) LaunchArkiv(flag, path);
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
        static const QITAB qit[] = { QITABENT(ArkivRootCommand, IExplorerCommand), { 0 } };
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
            add(SubKind::QuickCompress);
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
