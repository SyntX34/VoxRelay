#include "core/ProcessMonitor.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#else
#include <dirent.h>
#include <fstream>
#include <malloc.h>
#include <sstream>
#include <unistd.h>
#endif

namespace voxrelay {

ProcessMonitor& ProcessMonitor::Instance() {
    static ProcessMonitor inst;
    return inst;
}

ProcessMonitor::ProcessMonitor() {
    startTime_ = Utils::MonotonicSeconds();
    lastSampleTime_ = startTime_;
    unsigned int hw = std::thread::hardware_concurrency();
    cpuCores_ = hw > 0 ? static_cast<int>(hw) : 1;
}

#ifdef _WIN32

namespace {

double FileTimeToSeconds(const FILETIME& ft) {
    ULARGE_INTEGER uli{};
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return static_cast<double>(uli.QuadPart) / 10000000.0;
}

void CollectChildProcessesWin(DWORD parentPid, std::vector<ProcessEntry>& out) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32 pe{};
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ParentProcessID == parentPid) {
                ProcessEntry entry;
                entry.name = pe.szExeFile;
                entry.pid = static_cast<uint32_t>(pe.th32ProcessID);
                entry.threads = static_cast<uint32_t>(pe.cntThreads);

                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (hProc) {
                    PROCESS_MEMORY_COUNTERS_EX pmc{};
                    if (GetProcessMemoryInfo(hProc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
                        entry.memoryBytes = static_cast<uint64_t>(pmc.WorkingSetSize);
                    }
                    CloseHandle(hProc);
                }
                out.push_back(std::move(entry));
            }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
}

uint32_t CountOwnThreadsWin(DWORD selfPid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 1;
    uint32_t threads = 1;
    PROCESSENTRY32 pe{};
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ProcessID == selfPid) {
                threads = static_cast<uint32_t>(pe.cntThreads);
                break;
            }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return threads;
}

}

ProcessStats ProcessMonitor::Sample() {
    std::lock_guard<std::mutex> lock(mutex_);
    ProcessStats st;
    DWORD selfPid = GetCurrentProcessId();
    HANDLE hSelf = GetCurrentProcess();
    st.pid = static_cast<uint32_t>(selfPid);

    double now = Utils::MonotonicSeconds();
    st.uptimeSeconds = now - startTime_;

    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(hSelf, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        st.privateBytes = static_cast<uint64_t>(pmc.PrivateUsage);
        st.workingSetBytes = static_cast<uint64_t>(pmc.WorkingSetSize);
        st.peakWorkingSetBytes = static_cast<uint64_t>(pmc.PeakWorkingSetSize);
        st.commitBytes = static_cast<uint64_t>(pmc.PagefileUsage);
    }

    FILETIME createFt{}, exitFt{}, kernelFt{}, userFt{};
    if (GetProcessTimes(hSelf, &createFt, &exitFt, &kernelFt, &userFt)) {
        double totalCpu = FileTimeToSeconds(kernelFt) + FileTimeToSeconds(userFt);
        st.totalCpuSeconds = totalCpu;
        double dt = now - lastSampleTime_;
        if (dt > 0.05 && lastCpuSeconds_ > 0.0) {
            double dCpu = totalCpu - lastCpuSeconds_;
            double pct = (dCpu / (dt * static_cast<double>(cpuCores_))) * 100.0;
            st.cpuPercent = std::clamp(pct, 0.0, 100.0);
        }
        lastCpuSeconds_ = totalCpu;
        lastSampleTime_ = now;
    }

    if (st.cpuPercent > peakCpu_) peakCpu_ = st.cpuPercent;
    if (st.cpuPercent >= 25.0) spikeCount_++;
    st.peakCpuPercent = peakCpu_;
    st.cpuSpikeCount = spikeCount_;

    DWORD handles = 0;
    if (GetProcessHandleCount(hSelf, &handles)) {
        st.handleCount = static_cast<uint32_t>(handles);
    }
    st.threadCount = CountOwnThreadsWin(selfPid);

    ProcessEntry selfEntry;
    selfEntry.name = "VoxRelay";
    selfEntry.pid = st.pid;
    selfEntry.cpuPercent = st.cpuPercent;
    selfEntry.memoryBytes = st.privateBytes > 0 ? st.privateBytes : st.workingSetBytes;
    selfEntry.threads = st.threadCount;
    st.processes.push_back(std::move(selfEntry));
    CollectChildProcessesWin(selfPid, st.processes);

    history_.push_back(ProcessSample{st.cpuPercent, st.workingSetBytes});
    if (history_.size() > kMaxSamples) history_.pop_front();
    st.history.assign(history_.begin(), history_.end());
    return st;
}

bool ProcessMonitor::TrimMemory() {
    return SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1)) != 0;
}

#else

ProcessStats ProcessMonitor::Sample() {
    std::lock_guard<std::mutex> lock(mutex_);
    ProcessStats st;
    st.pid = static_cast<uint32_t>(getpid());

    double now = Utils::MonotonicSeconds();
    st.uptimeSeconds = now - startTime_;

    std::ifstream statusFile("/proc/self/status");
    std::string line;
    while (std::getline(statusFile, line)) {
        auto parseKb = [&](const std::string& prefix) -> uint64_t {
            if (line.rfind(prefix, 0) != 0) return 0;
            std::istringstream iss(line.substr(prefix.size()));
            uint64_t kb = 0;
            iss >> kb;
            return kb * 1024ULL;
        };
        if (line.rfind("VmRSS:", 0) == 0) st.workingSetBytes = parseKb("VmRSS:");
        else if (line.rfind("RssAnon:", 0) == 0) st.privateBytes = parseKb("RssAnon:");
        else if (line.rfind("VmHWM:", 0) == 0) st.peakWorkingSetBytes = parseKb("VmHWM:");
        else if (line.rfind("VmSize:", 0) == 0) st.commitBytes = parseKb("VmSize:");
        else if (line.rfind("Threads:", 0) == 0) {
            std::istringstream iss(line.substr(8));
            iss >> st.threadCount;
        }
    }
    if (st.privateBytes == 0) st.privateBytes = st.workingSetBytes;

    std::ifstream statFile("/proc/self/stat");
    if (statFile.is_open()) {
        std::string content;
        std::getline(statFile, content);
        size_t rparen = content.rfind(')');
        if (rparen != std::string::npos) {
            std::istringstream iss(content.substr(rparen + 2));
            std::string tok;
            unsigned long utime = 0, stime = 0;
            for (int i = 0; i < 11; ++i) iss >> tok;
            iss >> utime >> stime;
            long clk = sysconf(_SC_CLK_TCK);
            double totalCpu = clk > 0 ? static_cast<double>(utime + stime) / static_cast<double>(clk) : 0.0;
            st.totalCpuSeconds = totalCpu;
            double dt = now - lastSampleTime_;
            if (dt > 0.05 && lastCpuSeconds_ > 0.0) {
                double dCpu = totalCpu - lastCpuSeconds_;
                st.cpuPercent = std::clamp((dCpu / (dt * static_cast<double>(cpuCores_))) * 100.0, 0.0, 100.0);
            }
            lastCpuSeconds_ = totalCpu;
            lastSampleTime_ = now;
        }
    }

    if (st.cpuPercent > peakCpu_) peakCpu_ = st.cpuPercent;
    if (st.cpuPercent >= 25.0) spikeCount_++;
    st.peakCpuPercent = peakCpu_;
    st.cpuSpikeCount = spikeCount_;

    if (DIR* d = opendir("/proc/self/fd")) {
        uint32_t count = 0;
        while (readdir(d) != nullptr) count++;
        closedir(d);
        st.handleCount = count > 2 ? count - 2 : 0;
    }

    ProcessEntry selfEntry;
    selfEntry.name = "VoxRelay";
    selfEntry.pid = st.pid;
    selfEntry.cpuPercent = st.cpuPercent;
    selfEntry.memoryBytes = st.privateBytes;
    selfEntry.threads = st.threadCount;
    st.processes.push_back(std::move(selfEntry));

    history_.push_back(ProcessSample{st.cpuPercent, st.workingSetBytes});
    if (history_.size() > kMaxSamples) history_.pop_front();
    st.history.assign(history_.begin(), history_.end());
    return st;
}

bool ProcessMonitor::TrimMemory() {
    malloc_trim(0);
    return true;
}

#endif

Json ProcessMonitor::SampleToJson() {
    ProcessStats st = Sample();
    Json out = Json::MakeObject();
    out["pid"] = static_cast<int64_t>(st.pid);
    out["private_bytes"] = static_cast<int64_t>(st.privateBytes);
    out["working_set_bytes"] = static_cast<int64_t>(st.workingSetBytes);
    out["peak_working_set_bytes"] = static_cast<int64_t>(st.peakWorkingSetBytes);
    out["commit_bytes"] = static_cast<int64_t>(st.commitBytes);
    out["cpu_percent"] = st.cpuPercent;
    out["peak_cpu_percent"] = st.peakCpuPercent;
    out["cpu_spike_count"] = st.cpuSpikeCount;
    out["total_cpu_seconds"] = st.totalCpuSeconds;
    out["thread_count"] = static_cast<int64_t>(st.threadCount);
    out["handle_count"] = static_cast<int64_t>(st.handleCount);
    out["uptime_seconds"] = st.uptimeSeconds;

    Json procs = Json::MakeArray();
    for (const auto& p : st.processes) {
        Json item = Json::MakeObject();
        item["name"] = p.name;
        item["pid"] = static_cast<int64_t>(p.pid);
        item["cpu_percent"] = p.cpuPercent;
        item["memory_bytes"] = static_cast<int64_t>(p.memoryBytes);
        item["threads"] = static_cast<int64_t>(p.threads);
        procs.PushBack(std::move(item));
    }
    out["processes"] = std::move(procs);

    Json hist = Json::MakeArray();
    for (const auto& h : st.history) {
        Json item = Json::MakeObject();
        item["cpu"] = h.cpuPercent;
        item["mem"] = static_cast<int64_t>(h.memoryBytes);
        hist.PushBack(std::move(item));
    }
    out["history"] = std::move(hist);
    return out;
}

}
