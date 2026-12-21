#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace voxrelay {

struct ProcessResult {
    int exitCode = -1;
    std::string stdoutData;
    std::string stderrData;
};

/* Cross-platform child process wrapper with pipe I/O and hard termination. */
class ChildProcess {
public:
    ChildProcess();
    ~ChildProcess();

    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    bool Start(const std::vector<std::string>& args,
               const std::string& workingDir = "",
               bool pipeStdin = false,
               bool pipeStdout = true,
               bool pipeStderr = false);

    ptrdiff_t ReadStdout(void* buffer, size_t maxBytes);
    ptrdiff_t ReadStderr(void* buffer, size_t maxBytes);
    bool WriteStdin(const void* buffer, size_t bytes);
    void CloseStdin();
    void Terminate();
    int Wait();
    bool IsRunning() const;

    static ProcessResult RunCapture(const std::vector<std::string>& args,
                                    const std::string& stdinData = "",
                                    const std::string& workingDir = "");

private:
    struct Impl;
    Impl* impl_;
};

}
