#pragma once

#include <wx/wx.h>
#include <wx/filename.h>
#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <wx/dir.h>
#include <wx/datetime.h>
#include <vector>
#include <algorithm>

namespace ArkivSession {

    enum class JobType {
        BatchExtract = 0,
        BatchCompressSeparate = 1,
        SingleArchiveCompress = 2
    };

    struct JobSession {
        wxString jobId;
        wxString title;
        wxString createdAt;
        JobType type = JobType::BatchExtract;
        wxArrayString allItems;
        wxArrayString completedItems;
        wxString destination;
        wxString formatArgs;
        bool smartFolder = true;
        bool deleteAfter = false;
        bool ecoMode = false;

        size_t RemainingCount() const {
            return (allItems.GetCount() > completedItems.GetCount())
                ? (allItems.GetCount() - completedItems.GetCount()) : 0;
        }

        bool IsCompleted(const wxString& item) const {
            for (const auto& c : completedItems) {
                if (c.CmpNoCase(item) == 0) return true;
            }
            return false;
        }
    };

    inline wxString GetJobsDirectory() {
        wxString dir = wxStandardPaths::Get().GetUserLocalDataDir() + wxFILE_SEP_PATH + "PendingJobs";
        if (!wxDirExists(dir)) {
            wxFileName::Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        }
        return dir;
    }

    inline wxString GetJobFilePath(const wxString& jobId) {
        return GetJobsDirectory() + wxFILE_SEP_PATH + jobId + ".arkjob";
    }

    // حفظ الجلسة على القرص لاستئنافها في أي وقت (حتى بعد أيام أو إعادة تشغيل الجهاز)
    inline bool SaveJob(const JobSession& job) {
        if (job.jobId.IsEmpty()) return false;
        wxString path = GetJobFilePath(job.jobId);
        wxFileConfig cfg("Arkiv", "Arkiv", path, wxEmptyString, wxCONFIG_USE_LOCAL_FILE);

        cfg.Write("Meta/JobId", job.jobId);
        cfg.Write("Meta/Title", job.title);
        cfg.Write("Meta/CreatedAt", job.createdAt);
        cfg.Write("Meta/Type", static_cast<int>(job.type));
        cfg.Write("Settings/Destination", job.destination);
        cfg.Write("Settings/FormatArgs", job.formatArgs);
        cfg.Write("Settings/SmartFolder", job.smartFolder);
        cfg.Write("Settings/DeleteAfter", job.deleteAfter);
        cfg.Write("Settings/EcoMode", job.ecoMode);

        cfg.Write("Items/Total", static_cast<long>(job.allItems.GetCount()));
        for (size_t i = 0; i < job.allItems.GetCount(); ++i) {
            cfg.Write(wxString::Format("Items/Item_%zu", i), job.allItems[i]);
        }

        cfg.Write("Completed/Total", static_cast<long>(job.completedItems.GetCount()));
        for (size_t i = 0; i < job.completedItems.GetCount(); ++i) {
            cfg.Write(wxString::Format("Completed/Done_%zu", i), job.completedItems[i]);
        }

        return cfg.Flush();
    }

    inline bool LoadJob(const wxString& filePath, JobSession& outJob) {
        if (!wxFileExists(filePath)) return false;
        wxFileConfig cfg("Arkiv", "Arkiv", filePath, wxEmptyString, wxCONFIG_USE_LOCAL_FILE);

        outJob.jobId = cfg.Read("Meta/JobId", "");
        if (outJob.jobId.IsEmpty()) return false;
        outJob.title = cfg.Read("Meta/Title", "Arkiv Task");
        outJob.createdAt = cfg.Read("Meta/CreatedAt", "");
        outJob.type = static_cast<JobType>(cfg.ReadLong("Meta/Type", 0));
        outJob.destination = cfg.Read("Settings/Destination", "");
        outJob.formatArgs = cfg.Read("Settings/FormatArgs", "");
        outJob.smartFolder = cfg.ReadBool("Settings/SmartFolder", true);
        outJob.deleteAfter = cfg.ReadBool("Settings/DeleteAfter", false);
        outJob.ecoMode = cfg.ReadBool("Settings/EcoMode", false);

        outJob.allItems.Clear();
        long totalItems = cfg.ReadLong("Items/Total", 0);
        for (long i = 0; i < totalItems; ++i) {
            wxString val = cfg.Read(wxString::Format("Items/Item_%ld", i), "");
            if (!val.IsEmpty()) outJob.allItems.Add(val);
        }

        outJob.completedItems.Clear();
        long totalDone = cfg.ReadLong("Completed/Total", 0);
        for (long i = 0; i < totalDone; ++i) {
            wxString val = cfg.Read(wxString::Format("Completed/Done_%ld", i), "");
            if (!val.IsEmpty()) outJob.completedItems.Add(val);
        }
        return true;
    }

    inline void DeleteJob(const wxString& jobId) {
        wxString path = GetJobFilePath(jobId);
        if (wxFileExists(path)) {
            wxRemoveFile(path);
        }
    }

    // جلب كل المهام المعلّقة المحفوظة من أيام سابقة
    inline std::vector<JobSession> ListPendingJobs() {
        std::vector<JobSession> result;
        wxString dirPath = GetJobsDirectory();
        wxDir dir(dirPath);
        if (!dir.IsOpened()) return result;

        wxString filename;
        bool cont = dir.GetFirst(&filename, "*.arkjob", wxDIR_FILES);
        while (cont) {
            JobSession job;
            if (LoadJob(dirPath + wxFILE_SEP_PATH + filename, job)) {
                if (job.RemainingCount() > 0) {
                    result.push_back(std::move(job));
                }
                else {
                    wxRemoveFile(dirPath + wxFILE_SEP_PATH + filename);
                }
            }
            cont = dir.GetNext(&filename);
        }
        return result;
    }

    // إصلاح تلقائي لحرف القرص إذا تغير عند إعادة توصيل USB بعد أيام (مثلاً E:\ أصبح F:\)
    inline wxString ResolveRemovablePath(const wxString& originalPath) {
        if (wxFileExists(originalPath) || wxDirExists(originalPath)) return originalPath;
#ifdef _WIN32
        if (originalPath.Length() >= 3 && originalPath[1] == ':') {
            wxString relativePart = originalPath.Mid(2);
            for (wchar_t drive = L'D'; drive <= L'Z'; ++drive) {
                wxString candidate = wxString::Format(wxS("%lc:%s"), drive, relativePart);
                if (wxFileExists(candidate) || wxDirExists(candidate)) {
                    return candidate;
                }
            }
        }
#endif
        return originalPath;
    }

} // namespace ArkivSession

