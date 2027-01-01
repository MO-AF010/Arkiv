#pragma once

#include <wx/wx.h>
#include <wx/filename.h>
#include <wx/file.h>
#include <wx/stdpaths.h>
#include <wx/datetime.h>
#include <vector>
#include <random>
#include <cstdint>
#include <functional>
#include <exception>
#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

namespace ArkivSecurity {

    // 1. مسح سلسلة نصية حساسة (كلمة مرور) من الذاكرة فوراً
    inline void WipeMemoryString(wxString& str) {
        if (str.IsEmpty()) return;
#if defined(_WIN32) && wxCHECK_VERSION(3, 3, 0)
        // wx 3.3 wraps std::wstring directly and returns a reference from ToStdWstring(),
        // so this zeros the actual internal buffer before wxString releases it.
        const std::wstring& ws = str.ToStdWstring();
        if (!ws.empty()) {
            SecureZeroMemory(const_cast<wchar_t*>(ws.data()), ws.size() * sizeof(wchar_t));
        }
        str.Clear();
#elif defined(_WIN32)
        std::wstring ws = str.ToStdWstring();
        if (!ws.empty()) {
            SecureZeroMemory(&ws[0], ws.size() * sizeof(wchar_t));
        }
        str.Clear();
#else
        std::wstring ws = str.ToStdWstring();
        if (!ws.empty()) {
            volatile wchar_t* p = &ws[0];
            for (size_t i = 0; i < ws.size(); ++i) p[i] = 0;
        }
        str.Clear();
#endif
    }

    // 2. فحص المساحة الحرة مسبقاً على القرص (يدعم السعات الضخمة 64-bit / Multi-TB)
    inline bool CheckDiskSpace(const wxString& targetDir, uint64_t requiredBytes, bool isArabic, wxString& outErrorMsg) {
        if (requiredBytes == 0) return true;

        wxString checkPath = targetDir;
        while (!checkPath.IsEmpty() && !wxDirExists(checkPath)) {
            wxFileName fn(checkPath);
            wxString parent = fn.GetPath();
            if (parent == checkPath) break;
            checkPath = parent;
        }
        if (checkPath.IsEmpty()) return true;

        wxDiskspaceSize_t freeBytes = 0;
        if (!wxGetDiskSpace(checkPath, nullptr, &freeBytes)) {
            return true;
        }

        // هامش أمان 5% أو 25 MB أيهما أكبر للملفات المؤقتة والفهرسة
        uint64_t safetyMargin = std::max<uint64_t>(requiredBytes / 20, 25ULL * 1024ULL * 1024ULL);
        uint64_t totalNeeded = requiredBytes + safetyMargin;

        if (static_cast<uint64_t>(freeBytes.GetValue()) < totalNeeded) {
            double neededGB = static_cast<double>(totalNeeded) / (1024.0 * 1024.0 * 1024.0);
            double freeGB = static_cast<double>(freeBytes.GetValue()) / (1024.0 * 1024.0 * 1024.0);
            if (neededGB >= 1.0 || freeGB >= 1.0) {
                outErrorMsg = isArabic
                    ? wxString::Format(wxString::FromUTF8("المساحة الحرة على القرص غير كافية!\nالمطلوب تقريباً: %.2f GB\nالمتاح حالياً: %.2f GB"), neededGB, freeGB)
                    : wxString::Format("Insufficient free disk space!\nRequired (approx): %.2f GB\nAvailable: %.2f GB", neededGB, freeGB);
            }
            else {
                double neededMB = static_cast<double>(totalNeeded) / (1024.0 * 1024.0);
                double freeMB = static_cast<double>(freeBytes.GetValue()) / (1024.0 * 1024.0);
                outErrorMsg = isArabic
                    ? wxString::Format(wxString::FromUTF8("المساحة الحرة على القرص غير كافية!\nالمطلوب تقريباً: %.1f MB\nالمتاح حالياً: %.1f MB"), neededMB, freeMB)
                    : wxString::Format("Insufficient free disk space!\nRequired (approx): %.1f MB\nAvailable: %.1f MB", neededMB, freeMB);
            }
            return false;
        }
        return true;
    }

    // 3. فحص نظام الملفات (تنبيه حد 4GB على أقراص FAT32 القديمة)
    inline bool CheckFileSystemLimits(const wxString& targetDir, uint64_t maxSingleFileBytes, bool isArabic, wxString& outErrorMsg) {
        const uint64_t fat32Limit = (4ULL * 1024ULL * 1024ULL * 1024ULL) - 1ULL;
        if (maxSingleFileBytes <= fat32Limit) return true;

#ifdef _WIN32
        wxFileName fn(targetDir);
        wxString vol = fn.GetVolume();
        if (!vol.IsEmpty()) {
            wxString rootPath = vol + ":\\";
            wchar_t fsName[64] = { 0 };
            if (GetVolumeInformationW(rootPath.wc_str(), nullptr, 0, nullptr, nullptr, nullptr, fsName, 64)) {
                if (_wcsicmp(fsName, L"FAT32") == 0) {
                    outErrorMsg = isArabic
                        ? wxString::FromUTF8("القرص الوجهة يعمل بنظام FAT32 القديم الذي لا يدعم ملفات أكبر من 4 جيجابايت.\nيرجى اختيار قرص بنظام NTFS أو exFAT.")
                        : wxString("The destination drive uses legacy FAT32 which does not support files larger than 4 GB.\nPlease choose an NTFS or exFAT drive.");
                    return false;
                }
            }
        }
#else
        (void)targetDir; (void)isArabic; (void)outErrorMsg;
#endif
        return true;
    }

    // 4. منع دخول الجهاز في وضع السكون أثناء العمليات الطويلة (RAII)
    class SleepInhibitor {
    public:
        explicit SleepInhibitor(bool active = true) : m_active(active) {
#ifdef _WIN32
            if (m_active) {
                SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
            }
#endif
        }
        ~SleepInhibitor() {
#ifdef _WIN32
            if (m_active) {
                SetThreadExecutionState(ES_CONTINUOUS);
            }
#endif
        }
        SleepInhibitor(const SleepInhibitor&) = delete;
        SleepInhibitor& operator=(const SleepInhibitor&) = delete;
    private:
        bool m_active;
    };

    // 5. سجل تشخيصي صامت (Arkiv.log) لتوثيق أي خطأ غير متوقع في الخلفية
    inline void LogDiagnostic(const wxString& context, const wxString& message) {
        wxString logDir = wxStandardPaths::Get().GetUserLocalDataDir();
        if (!wxDirExists(logDir)) {
            wxFileName::Mkdir(logDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        }
        wxString logPath = logDir + wxFILE_SEP_PATH + "Arkiv.log";

        wxFile logFile;
        if (logFile.Open(logPath, wxFile::write_append)) {
            wxString timestamp = wxDateTime::Now().FormatISOCombined(' ');
            wxString line = wxString::Format("[%s] [%s] %s\n", timestamp, context, message);
            logFile.Write(line);
            logFile.Close();
        }
    }

    // 6. حارس الخيوط الخلفية (Safe Thread Guard) لمنع الانهيار المفاجئ
    template <typename Func>
    inline void ExecuteSafely(const wxString& taskName, Func&& fn, std::function<void(const wxString&)> onCrash = nullptr) {
        try {
            fn();
        }
        catch (const std::exception& ex) {
            wxString err = wxString::FromUTF8(ex.what());
            LogDiagnostic(taskName, "Exception: " + err);
            if (onCrash) onCrash(err);
        }
        catch (...) {
            wxString err = "Unknown background exception";
            LogDiagnostic(taskName, err);
            if (onCrash) onCrash(err);
        }
    }

} // namespace ArkivSecurity
