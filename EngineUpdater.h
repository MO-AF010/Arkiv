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
#include <shellapi.h>
#endif

#include "ArkivTrust.h"


namespace ArkivCore {

    struct EngineUpdateInfo {
        bool hasZstdSupport = false;
        bool updateAvailable = false;
        wxString localVersion;
        wxString latestVersion;
        wxString downloadUrl;
        wxString assetName;
        wxString sha256;
    };

    struct GithubReleaseAsset {
        wxString name;
        wxString url;
        wxString sha256;
    };

    class EngineUpdater {
    public:
        static constexpr const wchar_t* kTrustedEngineReleasePrefix =
            L"https://github.com/mcmilk/7-Zip-zstd/releases/";
        // Official 7-Zip-zstd repository canonical location (mcmilk repo transferred to 7-Zip-ZS).
        static constexpr const wchar_t* kTrustedEngineReleasePrefixCanonical =
            L"https://github.com/7-Zip-ZS/7-Zip-zstd/releases/";
        static constexpr const wchar_t* kTrustedAppReleasePrefix =
            L"https://github.com/MO-AF010/Arkiv/releases/download/";

        static bool IsTrustedEngineDownloadUrl(const wxString& url) {
            return ArkivSecurity::IsTrustedDownloadUrl(url, kTrustedEngineReleasePrefix) ||
                ArkivSecurity::IsTrustedDownloadUrl(url, kTrustedEngineReleasePrefixCanonical);
        }

        // Parses a JSON string literal starting at or after valuePos, decoding escapes.
        static bool JsonExtractStringAt(const std::string& json, size_t valuePos,
            std::string& out, size_t* outNext = nullptr) {
            size_t pos = valuePos;
            while (pos < json.size() &&
                (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
                ++pos;
            }
            if (pos >= json.size() || json[pos] != '"') return false;
            ++pos;
            std::string result;
            auto appendUtf8 = [&result](unsigned int cp) {
                if (cp < 0x80) {
                    result.push_back(static_cast<char>(cp));
                }
                else if (cp < 0x800) {
                    result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                    result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                else if (cp < 0x10000) {
                    result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                    result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                else {
                    result.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                    result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                    result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                };
            auto parseHex4 = [&json](size_t at, unsigned int& outVal) -> bool {
                if (at + 4 > json.size()) return false;
                unsigned int v = 0;
                for (size_t k = 0; k < 4; ++k) {
                    const char h = json[at + k];
                    unsigned int d = 0;
                    if (h >= '0' && h <= '9') d = static_cast<unsigned int>(h - '0');
                    else if (h >= 'a' && h <= 'f') d = static_cast<unsigned int>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') d = static_cast<unsigned int>(h - 'A' + 10);
                    else return false;
                    v = (v << 4) | d;
                }
                outVal = v;
                return true;
                };

            while (pos < json.size()) {
                const char c = json[pos++];
                if (c == '"') {
                    out = result;
                    if (outNext) *outNext = pos;
                    return true;
                }
                if (c == '\\' && pos < json.size()) {
                    const char e = json[pos++];
                    switch (e) {
                    case '"': result.push_back('"'); break;
                    case '\\': result.push_back('\\'); break;
                    case '/': result.push_back('/'); break;
                    case 'b': result.push_back('\b'); break;
                    case 'f': result.push_back('\f'); break;
                    case 'n': result.push_back('\n'); break;
                    case 'r': result.push_back('\r'); break;
                    case 't': result.push_back('\t'); break;
                    case 'u': {
                        unsigned int cp = 0;
                        if (parseHex4(pos, cp)) {
                            pos += 4;
                            if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 <= json.size() &&
                                json[pos] == '\\' && json[pos + 1] == 'u') {
                                unsigned int low = 0;
                                if (parseHex4(pos + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
                                    pos += 6;
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                }
                            }
                            appendUtf8(cp);
                        }
                        break;
                    }
                    default: result.push_back(e); break;
                    }
                }
                else {
                    result.push_back(c);
                }
            }
            return false;
        }

        // Extracts a top-level (or first matching) string field by key name.
        static bool JsonExtractStringByKey(const std::string& json, const std::string& key,
            std::string& out, size_t searchFrom = 0) {
            const std::string quoted = "\"" + key + "\"";
            const size_t keyPos = json.find(quoted, searchFrom);
            if (keyPos == std::string::npos) return false;
            const size_t colon = json.find(':', keyPos + quoted.size());
            if (colon == std::string::npos) return false;
            return JsonExtractStringAt(json, colon + 1, out);
        }

        // Parses release assets (name / browser_download_url / digest) from GitHub release JSON.
        static std::vector<GithubReleaseAsset> ParseGithubAssets(const std::string& json) {
            std::vector<GithubReleaseAsset> assets;
            const std::string urlKey = "\"browser_download_url\"";
            size_t pos = 0;
            size_t blockStart = 0;
            const size_t assetsPos = json.find("\"assets\"");
            if (assetsPos != std::string::npos) blockStart = assetsPos;

            while ((pos = json.find(urlKey, pos)) != std::string::npos) {
                const size_t colon = json.find(':', pos + urlKey.size());
                if (colon == std::string::npos) break;
                std::string urlRaw;
                size_t afterUrl = 0;
                if (!JsonExtractStringAt(json, colon + 1, urlRaw, &afterUrl)) {
                    pos = colon + 1;
                    continue;
                }

                GithubReleaseAsset asset;
                asset.url = wxString::FromUTF8(urlRaw);

                const size_t namePos = json.rfind("\"name\"", pos);
                if (namePos != std::string::npos && namePos >= blockStart) {
                    const size_t nameColon = json.find(':', namePos + 6);
                    std::string nameRaw;
                    if (nameColon != std::string::npos &&
                        JsonExtractStringAt(json, nameColon + 1, nameRaw)) {
                        asset.name = wxString::FromUTF8(nameRaw);
                    }
                }

                const size_t digestPos = json.rfind("\"digest\"", pos);
                if (digestPos != std::string::npos && digestPos >= blockStart) {
                    const size_t digestColon = json.find(':', digestPos + 8);
                    std::string digestRaw;
                    if (digestColon != std::string::npos &&
                        JsonExtractStringAt(json, digestColon + 1, digestRaw)) {
                        asset.sha256 = ArkivSecurity::NormalizeSha256(wxString::FromUTF8(digestRaw));
                    }
                }

                assets.push_back(asset);
                blockStart = afterUrl;
                pos = afterUrl;
            }
            return assets;
        }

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

            std::string tagRaw;
            if (JsonExtractStringByKey(json, "tag_name", tagRaw)) {
                info.latestVersion = wxString::FromUTF8(tagRaw);
            }
            std::string bodyRaw;
            wxString releaseNotes;
            if (JsonExtractStringByKey(json, "body", bodyRaw)) {
                releaseNotes = wxString::FromUTF8(bodyRaw);
            }

            const auto assets = ParseGithubAssets(json);
            auto pickEngineAsset = [&](bool allowNdm) -> const GithubReleaseAsset* {
                for (const auto& asset : assets) {
                    const wxString lowUrl = asset.url.Lower();
                    const wxString lowName = asset.name.Lower();
                    if (!IsTrustedEngineDownloadUrl(asset.url)) continue;
                    const bool isArchive = lowUrl.EndsWith(".exe") || lowUrl.EndsWith(".7z");
                    if (!isArchive || !lowName.Contains("x64") || lowName.Contains("arm")) continue;
                    if (!lowName.Contains("zstd")) continue;
                    if (!allowNdm && lowName.Contains("ndm")) continue;
                    return &asset;
                }
                return nullptr;
                };

            const GithubReleaseAsset* chosen = pickEngineAsset(false);
            if (!chosen) chosen = pickEngineAsset(true);
            if (chosen) {
                info.downloadUrl = chosen->url;
                info.assetName = chosen->name;
                info.sha256 = chosen->sha256;
                if (info.sha256.IsEmpty()) {
                    info.sha256 = ArkivSecurity::ExtractSha256FromReleaseNotes(releaseNotes, chosen->name);
                }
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

        static bool TrySwapEngineFiles(const wxString& newExe, const wxString& newDll, wxString& outError) {
#ifdef _WIN32
            const wxString assetsDir = GetAssetsDir();
            const wxString curExe = assetsDir + "\\7z.exe";
            const wxString curDll = assetsDir + "\\7z.dll";
            const wxString bakExe = curExe + ".bak";
            const wxString bakDll = curDll + ".bak";

            wxLogNull suppressWxSysErrors;
            if (wxFileExists(bakExe)) wxRemoveFile(bakExe);
            if (wxFileExists(bakDll)) wxRemoveFile(bakDll);

            if (!wxRenameFile(curExe, bakExe)) {
                outError = "Failed to replace 7z.exe (permission denied).";
                return false;
            }
            const bool hadOldDll = wxFileExists(curDll);
            if (hadOldDll && !wxRenameFile(curDll, bakDll)) {
                wxRenameFile(bakExe, curExe);
                outError = "Failed to replace 7z.dll (permission denied).";
                return false;
            }

            const bool copiedExe = wxCopyFile(newExe, curExe, true);
            const bool copiedDll = copiedExe && wxCopyFile(newDll, curDll, true);
            if (!copiedExe || !copiedDll) {
                wxRemoveFile(curExe);
                wxRemoveFile(curDll);
                wxRenameFile(bakExe, curExe);
                if (hadOldDll && wxFileExists(bakDll)) wxRenameFile(bakDll, curDll);
                outError = "Failed to write updated engine files.";
                return false;
            }

            if (wxFileExists(bakExe)) wxRemoveFile(bakExe);
            if (wxFileExists(bakDll)) wxRemoveFile(bakDll);
            return true;
#else
            (void)newExe; (void)newDll;
            outError = "Automatic engine update is only supported on Windows.";
            return false;
#endif
        }

        // Executed inside an elevated Arkiv.exe process
        // (--apply-engine-update "<extractDir>" "<exeSha256>" "<dllSha256>").
        static bool ApplyVerifiedEngineFiles(const wxString& extractDir, wxString& outError,
            const wxString& expectedExeSha256 = wxString(),
            const wxString& expectedDllSha256 = wxString()) {
#ifdef _WIN32
            const wxString newExe = extractDir + "\\7z.exe";
            const wxString newDll = extractDir + "\\7z.dll";
            if (!wxFileExists(newExe) || !wxFileExists(newDll)) {
                outError = "Extracted engine files were not found.";
                return false;
            }

            wxString peError;
            if (!ArkivSecurity::HasValidPeHeader(newExe, peError)) {
                outError = "Invalid engine executable (PE): " + peError;
                return false;
            }
            if (!ArkivSecurity::HasValidPeHeader(newDll, peError)) {
                outError = "Invalid engine library (PE): " + peError;
                return false;
            }

            if (!expectedExeSha256.IsEmpty() || !expectedDllSha256.IsEmpty()) {
                const wxString actualExe = ArkivSecurity::ComputeFileSha256(newExe);
                const wxString actualDll = ArkivSecurity::ComputeFileSha256(newDll);
                if (actualExe.IsEmpty() || actualDll.IsEmpty()) {
                    outError = "Security verification failed: unable to hash extracted engine files.";
                    return false;
                }
                if (!expectedExeSha256.IsEmpty() &&
                    !ArkivSecurity::Sha256Equals(actualExe, expectedExeSha256)) {
                    outError = "Security verification failed: engine executable SHA-256 mismatch.";
                    return false;
                }
                if (!expectedDllSha256.IsEmpty() &&
                    !ArkivSecurity::Sha256Equals(actualDll, expectedDllSha256)) {
                    outError = "Security verification failed: engine library SHA-256 mismatch.";
                    return false;
                }
            }
            return TrySwapEngineFiles(newExe, newDll, outError);
#else
            (void)extractDir; (void)expectedExeSha256; (void)expectedDllSha256;
            outError = "Automatic engine update is only supported on Windows.";
            return false;
#endif
        }

        static bool InstallEngineUpdateAtomic(const wxString& downloadUrl,
            std::shared_ptr<std::atomic_bool> alive, wxString& outError,
            const wxString& expectedSha256 = wxString()) {
#ifdef _WIN32
            if (!IsTrustedEngineDownloadUrl(downloadUrl)) {
                outError = "Security verification failed: untrusted engine download URL.";
                return false;
            }

            const wxString assetsDir = GetAssetsDir();
            const wxString curExe = assetsDir + "\\7z.exe";
            if (!wxFileExists(curExe)) {
                outError = "Local 7z.exe not found in Assets.";
                return false;
            }

            const wxString tempDir = wxFileName::GetTempDir() +
                wxString::Format("\\ArkivEngineUpdate_%lu_%llu",
                    static_cast<unsigned long>(GetCurrentProcessId()),
                    static_cast<unsigned long long>(GetTickCount64()));
            const wxString extractDir = tempDir + "\\extracted";
            wxFileName::Mkdir(extractDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);

            const wxString pkgPath = tempDir + "\\7z-zstd-pkg.bin";
            if (!DownloadFile(downloadUrl, pkgPath, alive)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Failed to download 7-Zip-zstd package.";
                return false;
            }
            if (!wxFileExists(pkgPath) || wxFileName::GetSize(pkgPath) <= 0) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Downloaded engine package is empty.";
                return false;
            }

            if (!expectedSha256.IsEmpty()) {
                const wxString normalizedExpected = ArkivSecurity::NormalizeSha256(expectedSha256);
                const wxString actualHash = ArkivSecurity::ComputeFileSha256(pkgPath);
                if (normalizedExpected.IsEmpty() || actualHash.IsEmpty() ||
                    !ArkivSecurity::Sha256Equals(actualHash, normalizedExpected)) {
                    wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                    outError = "Security verification failed: downloaded engine package SHA-256 mismatch.";
                    return false;
                }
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

            // 7-Zip-zstd official binaries are not Authenticode-signed. Validate the
            // downloaded package hash (when published), then verify both extracted
            // files are non-empty, structurally valid PE images before executing them.
            wxString peError;
            if (!ArkivSecurity::HasValidPeHeader(newExe, peError)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Security verification failed: invalid engine executable PE header (" + peError + ").";
                return false;
            }
            if (!ArkivSecurity::HasValidPeHeader(newDll, peError)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Security verification failed: invalid engine library PE header (" + peError + ").";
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

            wxString swapError;
            if (TrySwapEngineFiles(newExe, newDll, swapError)) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                return true;
            }

            const wxString newExeHash = ArkivSecurity::ComputeFileSha256(newExe);
            const wxString newDllHash = ArkivSecurity::ComputeFileSha256(newDll);
            if (newExeHash.IsEmpty() || newDllHash.IsEmpty()) {
                wxFileName::Rmdir(tempDir, wxPATH_RMDIR_RECURSIVE);
                outError = "Security verification failed: unable to hash extracted engine files.";
                return false;
            }

            // Destination is not writable by the current user (e.g. Program Files):
            // re-launch this executable elevated and let it perform the verified swap.
            const wxString selfExe = wxStandardPaths::Get().GetExecutablePath();
            wxString params = "--apply-engine-update \"" + extractDir + "\" \"" +
                newExeHash + "\" \"" + newDllHash + "\"";
            std::vector<wchar_t> paramsBuf(params.wc_str(), params.wc_str() + params.length());
            paramsBuf.push_back(L'\0');

            SHELLEXECUTEINFOW sei{};
            sei.cbSize = sizeof(sei);
            sei.fMask = SEE_MASK_NOCLOSEPROCESS;
            sei.lpVerb = L"runas";
            sei.lpFile = selfExe.wc_str();
            sei.lpParameters = paramsBuf.data();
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
            (void)downloadUrl; (void)alive; (void)expectedSha256;
            outError = "Automatic engine update is only supported on Windows.";
            return false;
#endif
        }
};

} // namespace ArkivCore




