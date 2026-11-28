#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <unistd.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace ArkivCore {

    enum class HardwareTier {
        LowEnd,     // <= 4 GB RAM or <= 2 Cores
        Balanced,   // 4 - 12 GB RAM and 4 - 6 Cores
        HighEnd     // >= 16 GB RAM and >= 8 Cores
    };

    struct AdaptiveProfile {
        HardwareTier tier = HardwareTier::Balanced;
        unsigned int totalCores = 2;
        unsigned int recommendedThreads = 2;
        uint64_t totalRamMB = 4096;
        uint64_t availRamMB = 2048;
        std::string dictSizeArg = "32m";   // -md=...
        std::string threadArg = "-mmt=2";  // -mmt=...
    };

    class AdaptiveEngine {
    public:
        static inline std::atomic<bool> s_ecoMode{ false };

        static void SetGlobalEcoMode(bool enabled) { s_ecoMode.store(enabled); }
        static bool IsGlobalEcoMode() { return s_ecoMode.load(); }

        static AdaptiveProfile Detect(bool ecoMode = false, const std::string& format = "7z") {
            AdaptiveProfile p;
            p.totalCores = std::max(1u, std::thread::hardware_concurrency());

#ifdef _WIN32
            MEMORYSTATUSEX mem{};
            mem.dwLength = sizeof(mem);
            if (GlobalMemoryStatusEx(&mem)) {
                p.totalRamMB = mem.ullTotalPhys / (1024ULL * 1024ULL);
                p.availRamMB = mem.ullAvailPhys / (1024ULL * 1024ULL);
            }
#elif defined(__APPLE__)
            uint64_t memBytes = 0; size_t len = sizeof(memBytes);
            if (sysctlbyname("hw.memsize", &memBytes, &len, nullptr, 0) == 0 && memBytes > 0) {
                p.totalRamMB = memBytes / (1024ULL * 1024ULL);
                p.availRamMB = p.totalRamMB / 2;
                vm_size_t pgSize = 4096; host_page_size(mach_host_self(), &pgSize);
                vm_statistics64_data_t vmStat{}; mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
                if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vmStat), &cnt) == KERN_SUCCESS) {
                    p.availRamMB = (static_cast<uint64_t>(vmStat.free_count + vmStat.inactive_count) * pgSize) / (1024ULL * 1024ULL);
                }
            }
#else
            long pages = sysconf(_SC_PHYS_PAGES);
            long availPages = sysconf(_SC_AVPHYS_PAGES);
            long pageSize = sysconf(_SC_PAGE_SIZE);
            if (pages > 0 && pageSize > 0) {
                p.totalRamMB = (static_cast<uint64_t>(pages) * pageSize) / (1024ULL * 1024ULL);
                p.availRamMB = (availPages > 0) ? (static_cast<uint64_t>(availPages) * pageSize) / (1024ULL * 1024ULL) : (p.totalRamMB / 2);
            }
#endif

            if (p.totalRamMB <= 4500 || p.availRamMB < 1800 || p.totalCores <= 2) {
                p.tier = HardwareTier::LowEnd;
            }
            else if (p.totalRamMB >= 15000 && p.availRamMB >= 6000 && p.totalCores >= 8) {
                p.tier = HardwareTier::HighEnd;
            }
            else {
                p.tier = HardwareTier::Balanced;
            }

            if (ecoMode) {
                p.recommendedThreads = std::clamp(p.totalCores / 2, 1u, 4u);
            }
            else {
                switch (p.tier) {
                case HardwareTier::LowEnd:
                    p.recommendedThreads = (p.totalCores > 1) ? (p.totalCores - 1) : 1;
                    break;
                case HardwareTier::Balanced:
                    p.recommendedThreads = (p.totalCores > 2) ? (p.totalCores - 1) : p.totalCores;
                    break;
                case HardwareTier::HighEnd:
                    p.recommendedThreads = p.totalCores;
                    break;
                }
            }

            if (format == "7z") {
                if (ecoMode || p.tier == HardwareTier::LowEnd) {
                    p.dictSizeArg = (p.availRamMB < 1200) ? "8m" : "16m";
                }
                else if (p.tier == HardwareTier::Balanced) {
                    p.dictSizeArg = "64m";
                }
                else {
                    p.dictSizeArg = (p.availRamMB >= 12000) ? "256m" : "128m";
                }
            }
            else {
                p.dictSizeArg = "32k";
            }

            p.threadArg = "-mmt=" + std::to_string(p.recommendedThreads);
            return p;
        }

        static void ApplyProcessEcoMode(
#ifdef _WIN32
            HANDLE hProcess,
#else
            int pid,
#endif
            bool enable) {
#ifdef _WIN32
            if (!hProcess) return;
            SetPriorityClass(hProcess, enable ? BELOW_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);

            PROCESS_POWER_THROTTLING_STATE powerState{};
            powerState.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
            powerState.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
            powerState.StateMask = enable ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0;
            SetProcessInformation(hProcess, ProcessPowerThrottling, &powerState, sizeof(powerState));
#else
            if (pid > 0) {
                setpriority(PRIO_PROCESS, static_cast<id_t>(pid), enable ? 10 : 0);
            }
#endif
        }
    };

} // namespace ArkivCore
