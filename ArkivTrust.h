#pragma once

#include <wx/wx.h>
#include <wx/filefn.h>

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

    // Verifies the Authenticode signature of an executable/DLL and checks that the
    // signing chain is trusted by Windows. Used before ever executing a downloaded
    // or extracted update payload.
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
