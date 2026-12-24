#pragma once
#include <wx/wx.h>
#include <wx/config.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>
#include <vector>
#include <string>
#include <atomic>
#include <memory>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif


namespace ArkivCore {

    struct EngineUpdateInfo {
        bool hasZstdSupport = false;
        bool updateAvailable = false;
        wxString localVersion;
        wxString latestVersion;
        wxString downloadUrl;
    };

    class EngineUpdater {
    public:
        static wxString GetAssetsDir() {
            const wxString appDir = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
            return appDir + wxFILE_SEP_PATH + "Assets";
        }

        static bool ProbeLocalEngine(wxString& outVersion, bool& outHasZstd) {
            outVersion = "unknown";
            outHasZstd = false;
#ifdef _WIN32
            const wxString sevenZip = GetAssetsDir() + "\\7z.exe";
            if (!wxFileExists(sevenZip)) return false;

            wxArrayString output, errors;
            long rc = wxExecute("\"" + sevenZip + "\" i", output, errors, wxEXEC_SYNC | wxEXEC_NODISABLE);
            if (rc != 0) return false;

            for (const wxString& line : output) {
                wxString trimmed = line;
                trimmed.Trim(true).Trim(false);
                if (trimmed.StartsWith("7-Zip") && outVersion == "unknown") {
                    outVersion = trimmed;
                }
                if (trimmed.Lower().Contains("zstd")) {
                    outHasZstd = true;
                }
            }
            return true;
#else
            return false;
#endif
        }

        static bool FetchGithubLatest(const wchar_t* apiPath, std::string& outJson) {
#ifdef _WIN32
            auto tryMode = [&](DWORD accessType) -> bool {
                outJson.clear();
                HINTERNET hSession = WinHttpOpen(L"Arkiv-EngineUpdater/1.3", accessType,
                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
                if (!hSession) return false;

                DWORD secProto = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000;
                WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secProto, sizeof(secProto));

                bool ok = false;
                std::wstring hostName = std::wstring(L"api") + L".github.com";
                HINTERNET hConnect = WinHttpConnect(hSession, hostName.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
                if (hConnect) {
                    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", apiPath,
                        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
                    if (hReq) {
                        WinHttpAddRequestHeaders(hReq,
                            L"User-Agent: Arkiv-EngineUpdater/1.3\r\nAccept: application/vnd.github+json\r\n",
                            (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
                        if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
                            WinHttpReceiveResponse(hReq, nullptr)) {
                            DWORD statusCode = 0, sz = sizeof(statusCode);
                            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                nullptr, &statusCode, &sz, nullptr);
                            if (statusCode == 200) {
                                DWORD avail = 0;
                                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                                    std::vector<char> buf(avail + 1, 0);
                                    DWORD readBytes = 0;
                                    if (WinHttpReadData(hReq, buf.data(), avail, &readBytes) && readBytes > 0) {
                                        outJson.append(buf.data(), readBytes);
                                    }
                                }
                                ok = !outJson.empty();
                            }
                        }
                        WinHttpCloseHandle(hReq);
                    }
                    WinHttpCloseHandle(hConnect);
                }
                WinHttpCloseHandle(hSession);
                return ok;
                };
            return tryMode(WINHTTP_ACCESS_TYPE_NO_PROXY) || tryMode(WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY);
#else
            (void)apiPath; (void)outJson;
            return false;
#endif
        }

        static EngineUpdateInfo CheckEngineUpdate() {
            EngineUpdateInfo info;
            ProbeLocalEngine(info.localVersion, info.hasZstdSupport);

#ifdef _WIN32
            std::string json;
            if (!FetchGithubLatest(L"/repos/mcmilk/7-Zip-zstd/releases/latest", json)) {
                return info;
            }

            size_t tagPos = json.find("\"tag_name\"");
            if (tagPos != std::string::npos) {
                size_t q1 = json.find('"', json.find(':', tagPos) + 1);
                size_t q2 = json.find('"', q1 + 1);
                if (q1 != std::string::npos && q2 != std::string::npos) {
                    info.latestVersion = wxString::FromUTF8(json.substr(q1 + 1, q2 - q1 - 1));
                }
            }

            size_t pos = 0;
            while ((pos = json.find("\"browser_download_url\"", pos)) != std::string::npos) {
                size_t q1 = json.find('"', json.find(':', pos) + 1);
                size_t q2 = json.find('"', q1 + 1);
                if (q1 == std::string::npos || q2 == std::string::npos) break;
                wxString url = wxString::FromUTF8(json.substr(q1 + 1, q2 - q1 - 1));
                wxString low = url.Lower();
                if (low.Contains("x64") && (low.EndsWith(".exe") || low.EndsWith(".7z")) && !low.Contains("arm")) {
                    info.downloadUrl = url;
                    break;
                }
                pos = q2 + 1;
            }

            if (!info.downloadUrl.IsEmpty() && !info.latestVersion.IsEmpty()) {
                wxString cleanTag = info.latestVersion;
                if (cleanTag.StartsWith("v") || cleanTag.StartsWith("V")) cleanTag = cleanTag.Mid(1);
                wxString baseVer = cleanTag.BeforeFirst('-');
                wxConfig engCfg("Arkiv");
                wxString savedTag = engCfg.Read("EngineLatestTag", "");
                bool alreadyInstalled = (savedTag == info.latestVersion) || (!baseVer.IsEmpty() && info.localVersion.Contains(baseVer));
                if (!info.hasZstdSupport || !alreadyInstalled) {
                    info.updateAvailable = true;
                }
            }
#endif
            return info;
        }

        static bool DownloadFile(const wxString& url, const wxString& destPath, std::shared_ptr<std::atomic_bool> alive) {
#ifdef _WIN32
            URL_COMPONENTSW uc{};
            uc.dwStructSize = sizeof(uc);
            std::vector<wchar_t> host(256, L'\0'), path(2048, L'\0');
            uc.lpszHostName = host.data(); uc.dwHostNameLength = (DWORD)host.size();
            uc.lpszUrlPath = path.data(); uc.dwUrlPathLength = (DWORD)path.size();

            if (!WinHttpCrackUrl(url.wc_str(), 0, 0, &uc)) return false;

            HINTERNET hSession = WinHttpOpen(L"Arkiv-EngineUpdater/1.3", WINHTTP_ACCESS_TYPE_NO_PROXY,
                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (!hSession) return false;

            DWORD secProto = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000;
            WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &secProto, sizeof(secProto));

            bool ok = false;
            HINTERNET hConnect = WinHttpConnect(hSession, host.data(), uc.nPort, 0);
            if (hConnect) {
                DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
                HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path.data(), nullptr,
                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
                if (hReq) {
                    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
                    WinHttpAddRequestHeaders(hReq, L"User-Agent: Arkiv-EngineUpdater/1.3\r\n",
                        (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

                    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
                        WinHttpReceiveResponse(hReq, nullptr)) {
                        wxFile out(destPath, wxFile::write);
                        if (out.IsOpened()) {
                            DWORD avail = 0;
                            std::vector<char> buf(65536);
                            while ((!alive || alive->load()) && WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                                DWORD toRead = std::min<DWORD>(avail, (DWORD)buf.size());
                                DWORD readBytes = 0;
                                if (WinHttpReadData(hReq, buf.data(), toRead, &readBytes) && readBytes > 0) {
                                    out.Write(buf.data(), readBytes);
                                }
                            }
                            out.Close();
                            ok = wxFileExists(destPath) && wxFileName::GetSize(destPath) > 200000;
                        }
                    }
                    WinHttpCloseHandle(hReq);
                }
                WinHttpCloseHandle(hConnect);
            }
            WinHttpCloseHandle(hSession);
            return ok;
#else
            (void)url; (void)destPath; (void)alive;
            return false;
#endif
        }

        static bool InstallEngineUpdateAtomic(const wxString& downloadUrl, std::shared_ptr<std::atomic_bool> alive, wxString& outError) {
#ifdef _WIN32
            const wxString assetsDir = GetAssetsDir();
            const wxString curExe = assetsDir + "\\7z.exe";
            const wxString curDll = assetsDir + "\\7z.dll";
            if (!wxFileExists(curExe)) {
                outError = "Local 7z.exe not found in Assets.";
                return false;
            }

            const wxString tempDir = wxFileName::GetTempDir() + "\\ArkivEngineUpdate_" + wxString::Format("%lu", GetCurrentProcessId());
            const wxString extractDir = tempDir + "\\extracted";
            wxFileName::Mkdir(extractDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

            const wxString pkgPath = tempDir + "\\7z-zstd-pkg.bin";
            if (!DownloadFile(downloadUrl, pkgPath, alive)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Failed to download 7-Zip-zstd package.";
                return false;
            }

            wxString extCmd = "\"" + curExe + "\" e \"" + pkgPath + "\" -o\"" + extractDir + "\" 7z.exe 7z.dll -r -y";
            long extRc = wxExecute(extCmd, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
            const wxString newExe = extractDir + "\\7z.exe";
            const wxString newDll = extractDir + "\\7z.dll";

            if (extRc != 0 || !wxFileExists(newExe) || !wxFileExists(newDll)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Downloaded archive did not contain valid 7z.exe and 7z.dll.";
                return false;
            }

            wxArrayString probeOut, probeErr;
            long probeRc = wxExecute("\"" + newExe + "\" i", probeOut, probeErr, wxEXEC_SYNC | wxEXEC_NODISABLE);
            bool verifiedZstd = false;
            if (probeRc == 0) {
                for (const wxString& line : probeOut) {
                    if (line.Lower().Contains("zstd")) { verifiedZstd = true; break; }
                }
            }
            if (!verifiedZstd) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Security verification failed: new engine failed integrity or Zstd codec check.";
                return false;
            }

            wxLogNull suppressWxSysErrors;
            const wxString bakExe = curExe + ".bak";
            const wxString bakDll = curDll + ".bak";
            if (wxFileExists(bakExe)) wxRemoveFile(bakExe);
            if (wxFileExists(bakDll)) wxRemoveFile(bakDll);

            bool movedOldExe = wxRenameFile(curExe, bakExe);
            bool movedOldDll = wxFileExists(curDll) ? wxRenameFile(curDll, bakDll) : true;

            if (movedOldExe && movedOldDll &&
                wxCopyFile(newExe, curExe, true) && wxCopyFile(newDll, curDll, true)) {
                if (wxFileExists(bakExe)) wxRemoveFile(bakExe);
                if (wxFileExists(bakDll)) wxRemoveFile(bakDll);
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                return true;
            }

            if (wxFileExists(bakExe) && !wxFileExists(curExe)) wxRenameFile(bakExe, curExe, true);
            if (wxFileExists(bakDll) && !wxFileExists(curDll)) wxRenameFile(bakDll, curDll, true);

            const wxString batPath = tempDir + "\\atomic_update.cmd";
            {
                wxFile bat(batPath, wxFile::write);
                if (bat.IsOpened()) {
                    bat.Write("@echo off\r\n");
                    bat.Write("if exist \"" + bakExe + "\" del /f /q \"" + bakExe + "\"\r\n");
                    bat.Write("if exist \"" + bakDll + "\" del /f /q \"" + bakDll + "\"\r\n");
                    bat.Write("move /y \"" + curExe + "\" \"" + bakExe + "\" >nul || exit /b 1\r\n");
                    if (wxFileExists(curDll)) {
                        bat.Write("move /y \"" + curDll + "\" \"" + bakDll + "\" >nul\r\n");
                    }
                    bat.Write("copy /y \"" + newExe + "\" \"" + curExe + "\" >nul || goto :rollback\r\n");
                    bat.Write("copy /y \"" + newDll + "\" \"" + curDll + "\" >nul || goto :rollback\r\n");


                    bat.Write("if exist \"" + bakExe + "\" del /f /q \"" + bakExe + "\"\r\n");
                    bat.Write("if exist \"" + bakDll + "\" del /f /q \"" + bakDll + "\"\r\n");
                    bat.Write("exit /b 0\r\n");



                    bat.Write(":rollback\r\n");
                    bat.Write("if exist \"" + bakExe + "\" move /y \"" + bakExe + "\" \"" + curExe + "\" >nul\r\n");
                    bat.Write("if exist \"" + bakDll + "\" move /y \"" + bakDll + "\" \"" + curDll + "\" >nul\r\n");



                    bat.Write("exit /b 1\r\n");
                }
            }




            SHELLEXECUTEINFOW sei{};
            sei.cbSize = sizeof(sei);



            sei.fMask = SEE_MASK_NOCLOSEPROCESS;
            sei.lpVerb = L"runas";
            sei.lpFile = L"powershell.exe";



            wxString cmdParams = "-NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -Command \"& cmd.exe /c '\"" + batPath + "\"'\"";
            sei.lpParameters = cmdParams.wc_str();


            sei.nShow = SW_HIDE;

      

      bool elevatedOk = false;
            if (ShellExecuteExW(&sei) && sei.hProcess) {


                WaitForSingleObject(sei.hProcess, 30000);
                DWORD exitCode = 1;


                GetExitCodeProcess(sei.hProcess, &exitCode);
                CloseHandle(sei.hProcess);


                elevatedOk = (exitCode == 0);
            }



            wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);


            if (!elevatedOk) {
                outError = "Administrator permission required to update engine in Program Files.";


                return false;
            }


            return true;
#else


            (void)downloadUrl; (void)alive;
            outError = "Automatic engine update is currently supported on Windows.";
            return false;
#endif
        }
};

} // namespace ArkivCore




