#pragma once

#include <wx/wx.h>
#include <wx/filefn.h>
#include <wx/file.h>
#include <wx/arrstr.h>
#include <wx/tokenzr.h>
#include <cstdint>
#include "ArkivIntegrity.h"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#ifdef _MSC_VER
#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#endif
#endif

namespace ArkivSecurity {

    // Only accept download URLs that stay inside a hard-coded official release prefix.
    inline bool IsTrustedDownloadUrl(const wxString& url, const wxString& requiredPrefix) {
        if (url.IsEmpty() || requiredPrefix.IsEmpty()) return false;
        if (url.Contains(" ") || url.Contains("\t") || url.Contains("\r") || url.Contains("\n")) return false;
        return url.Lower().StartsWith(requiredPrefix.Lower());
    }

    // Accepts "sha256:<hex>" or raw "<hex>" and returns canonical lowercase 64-char hex
    // (or an empty string when the input is not a valid SHA-256 digest).
    inline wxString NormalizeSha256(const wxString& raw) {
        wxString s = raw;
        s.Trim(true).Trim(false);
        if (s.Lower().StartsWith("sha256:")) s = s.Mid(7);
        s.Trim(true).Trim(false);
        if (s.length() != 64) return wxEmptyString;
        s.MakeLower();
        for (size_t i = 0; i < s.length(); ++i) {
            const wxUniChar c = s[i];
            const bool isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            if (!isHex) return wxEmptyString;
        }
        return s;
    }

    inline bool Sha256Equals(const wxString& a, const wxString& b) {
        const wxString na = NormalizeSha256(a);
        const wxString nb = NormalizeSha256(b);
        if (na.IsEmpty() || nb.IsEmpty()) return false;
        unsigned char diff = 0;
        for (size_t i = 0; i < 64; ++i) {
            diff |= static_cast<unsigned char>(na[i].GetValue() ^ nb[i].GetValue());
        }
        return diff == 0;
    }

    inline wxString ComputeFileSha256(const wxString& filePath) {
        return ArkivIntegrity::ComputeFileSHA256(filePath);
    }

    // Validates that a file is non-empty and starts with a structurally valid
    // DOS ("MZ") + PE ("PE\0\0") header before it is ever executed or swapped in.
    inline bool HasValidPeHeader(const wxString& filePath, wxString& outError) {
        if (filePath.IsEmpty() || !wxFileExists(filePath)) {
            outError = "File not found.";
            return false;
        }

        wxFile file(filePath, wxFile::read);
        if (!file.IsOpened()) {
            outError = "Unable to open file for PE validation.";
            return false;
        }

        const wxFileOffset fileSize = file.Length();
        if (fileSize <= 0) {
            outError = "File is empty.";
            return false;
        }
        if (fileSize < 64) {
            outError = "File is too small to contain a valid PE header.";
            return false;
        }

        unsigned char dosHeader[64] = { 0 };
        if (file.Read(dosHeader, 64) != 64 || dosHeader[0] != 'M' || dosHeader[1] != 'Z') {
            outError = "Missing MZ executable header.";
            return false;
        }

        const uint32_t peOffset =
            static_cast<uint32_t>(dosHeader[0x3C]) |
            (static_cast<uint32_t>(dosHeader[0x3D]) << 8) |
            (static_cast<uint32_t>(dosHeader[0x3E]) << 16) |
            (static_cast<uint32_t>(dosHeader[0x3F]) << 24);
        if (peOffset < 0x40 || static_cast<wxFileOffset>(peOffset) + 4 > fileSize) {
            outError = "Invalid PE header offset.";
            return false;
        }
        if (file.Seek(static_cast<wxFileOffset>(peOffset)) == wxInvalidOffset) {
            outError = "Unable to seek to PE header.";
            return false;
        }

        unsigned char peSignature[4] = { 0 };
        if (file.Read(peSignature, 4) != 4 ||
            peSignature[0] != 'P' || peSignature[1] != 'E' ||
            peSignature[2] != 0 || peSignature[3] != 0) {
            outError = "Missing PE signature.";
            return false;
        }
        return true;
    }

    // Extracts a SHA-256 digest published in release notes next to the asset name
    // (fallback when the GitHub API asset "digest" field is unavailable).
    inline wxString ExtractSha256FromReleaseNotes(const wxString& notes, const wxString& assetName) {
        if (notes.IsEmpty()) return wxEmptyString;
        const wxString assetLower = assetName.Lower();
        const wxArrayString lines = wxSplit(notes, '\n', '\0');

        auto findHashInLine = [](const wxString& line) -> wxString {
            const wxString lower = line.Lower();
            auto isHexChar = [](wxUniChar c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            };
            for (size_t i = 0; i + 64 <= lower.length(); ++i) {
                bool allHex = true;
                for (size_t j = 0; j < 64; ++j) {
                    if (!isHexChar(lower[i + j])) { allHex = false; break; }
                }
                if (!allHex) continue;
                if (i > 0 && isHexChar(lower[i - 1])) continue;
                if (i + 64 < lower.length() && isHexChar(lower[i + 64])) continue;
                return lower.Mid(i, 64);
            }
            return wxEmptyString;
        };

        bool prevMentionedAsset = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            const wxString line = lines[i];
            const wxString lineLower = line.Lower();
            const bool mentionsAsset = !assetLower.IsEmpty() && lineLower.Contains(assetLower);
            if (mentionsAsset || prevMentionedAsset) {
                const wxString hash = findHashInLine(line);
                if (!hash.IsEmpty()) return hash;
            }
            prevMentionedAsset = mentionsAsset;
        }
        return wxEmptyString;
    }

    // Verifies the Authenticode signature of an executable/DLL and checks that the
    // signing chain is trusted by Windows. Used when a commercial signature exists.
    inline bool VerifyAuthenticodeSignature(const wxString& filePath, wxString& outError) {
#ifdef _WIN32
        if (filePath.IsEmpty() || !wxFileExists(filePath)) {
            outError = "File not found for signature verification.";
            return false;
        }

        WINTRUST_FILE_INFO fileInfo{};
        fileInfo.cbStruct = sizeof(fileInfo);
        fileInfo.pcwszFilePath = filePath.wc_str();

        GUID policyGuid = WINTRUST_ACTION_GENERIC_VERIFY_V2;

        WINTRUST_DATA trustData{};
        trustData.cbStruct = sizeof(trustData);
        trustData.dwUIChoice = WTD_UI_NONE;
        trustData.fdwRevocationChecks = WTD_REVOKE_NONE;
        trustData.dwUnionChoice = WTD_CHOICE_FILE;
        trustData.pFile = &fileInfo;
        trustData.dwStateAction = WTD_STATEACTION_VERIFY;
        trustData.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
        trustData.dwUIContext = WTD_UICONTEXT_EXECUTE;

        LONG status = WinVerifyTrust(nullptr, &policyGuid, &trustData);

        trustData.dwStateAction = WTD_STATEACTION_CLOSE;
        WinVerifyTrust(nullptr, &policyGuid, &trustData);

        if (status == ERROR_SUCCESS) return true;

        outError = wxString::Format("Authenticode signature verification failed (0x%08lX).",
            static_cast<unsigned long>(status));
        return false;
#else
        (void)filePath;
        outError = "Authenticode verification is only supported on Windows.";
        return false;
#endif
    }

} // namespace ArkivSecurity
