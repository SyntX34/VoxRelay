#pragma once

#include "core/Json.hpp"

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace voxrelay {

struct ProcessEntry {
    std::string name;
    uint32_t pid = 0;
    double cpuPercent = 0.0;
    uint64_t memoryBytes = 0;
    uint32_t threads = 0;
};

struct ProcessSample {
    double cpuPercent = 0.0;
    uint64_t memoryBytes = 0;
};

struct ProcessStats {
    uint32_t pid = 0;
    uint64_t privateBytes = 0;
    uint64_t workingSetBytes = 0;
    uint64_t peakWorkingSetBytes = 0;
    uint64_t commitBytes = 0;
    double cpuPercent = 0.0;
    double peakCpuPercent = 0.0;
    int cpuSpikeCount = 0;
    double totalCpuSeconds = 0.0;
    uint32_t threadCount = 0;
    uint32_t handleCount = 0;
    double uptimeSeconds = 0.0;
    std::vector<ProcessEntry> processes;
    std::vector<ProcessSample> history;
};

class ProcessMonitor {
public:
    static ProcessMonitor& Instance();

    ProcessStats Sample();
    bool TrimMemory();
    Json SampleToJson();

private:
    ProcessMonitor();

    std::mutex mutex_;
    double startTime_ = 0.0;
    double lastSampleTime_ = 0.0;
    double lastCpuSeconds_ = 0.0;
    double peakCpu_ = 0.0;
    int spikeCount_ = 0;
    int cpuCores_ = 1;
    std::deque<ProcessSample> history_;
    static constexpr size_t kMaxSamples = 60;
};

}
