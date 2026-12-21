#include "core/Process.hpp"

#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace voxrelay {

#ifdef _WIN32

namespace {

std::string QuoteWinArg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
        return arg;
    }
    std::string out;
    out.push_back('"');
    for (auto it = arg.begin();; ++it) {
        size_t backslashes = 0;
        while (it != arg.end() && *it == '\\') {
            ++it;
            ++backslashes;
        }
        if (it == arg.end()) {
            out.append(backslashes * 2, '\\');
            break;
        } else if (*it == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
        } else {
            out.append(backslashes, '\\');
            out.push_back(*it);
        }
    }
    out.push_back('"');
    return out;
}

}

struct ChildProcess::Impl {
    HANDLE processHandle = nullptr;
    HANDLE threadHandle = nullptr;
    HANDLE stdinWrite = nullptr;
    HANDLE stdoutRead = nullptr;
    HANDLE stderrRead = nullptr;
    bool running = false;
};

ChildProcess::ChildProcess() : impl_(new Impl()) {}

ChildProcess::~ChildProcess() {
    Terminate();
    CloseStdin();
    if (impl_->stdoutRead) CloseHandle(impl_->stdoutRead);
    if (impl_->stderrRead) CloseHandle(impl_->stderrRead);
    if (impl_->threadHandle) CloseHandle(impl_->threadHandle);
    if (impl_->processHandle) CloseHandle(impl_->processHandle);
    delete impl_;
}

bool ChildProcess::Start(const std::vector<std::string>& args,
                         const std::string& workingDir,
                         bool pipeStdin,
                         bool pipeStdout,
                         bool pipeStderr) {
    if (args.empty()) return false;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdinRead = nullptr;
    HANDLE stdoutWrite = nullptr;
    HANDLE stderrWrite = nullptr;

    if (pipeStdin) {
        if (!CreatePipe(&stdinRead, &impl_->stdinWrite, &sa, 0)) return false;
        SetHandleInformation(impl_->stdinWrite, HANDLE_FLAG_INHERIT, 0);
    }
    if (pipeStdout) {
        if (!CreatePipe(&impl_->stdoutRead, &stdoutWrite, &sa, 0)) return false;
        SetHandleInformation(impl_->stdoutRead, HANDLE_FLAG_INHERIT, 0);
    }
    if (pipeStderr) {
        if (!CreatePipe(&impl_->stderrRead, &stderrWrite, &sa, 0)) return false;
        SetHandleInformation(impl_->stderrRead, HANDLE_FLAG_INHERIT, 0);
    }

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = pipeStdin ? stdinRead : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = pipeStdout ? stdoutWrite : GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = pipeStderr ? stderrWrite : GetStdHandle(STD_ERROR_HANDLE);

    std::string cmdLine;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) cmdLine.push_back(' ');
        cmdLine += QuoteWinArg(args[i]);
    }

    PROCESS_INFORMATION pi{};
    std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back('\0');

    BOOL ok = CreateProcessA(
        nullptr,
        cmdBuf.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        workingDir.empty() ? nullptr : workingDir.c_str(),
        &si,
        &pi
    );

    if (stdinRead) CloseHandle(stdinRead);
    if (stdoutWrite) CloseHandle(stdoutWrite);
    if (stderrWrite) CloseHandle(stderrWrite);

    if (!ok) {
        CloseStdin();
        if (impl_->stdoutRead) { CloseHandle(impl_->stdoutRead); impl_->stdoutRead = nullptr; }
        if (impl_->stderrRead) { CloseHandle(impl_->stderrRead); impl_->stderrRead = nullptr; }
        return false;
    }

    impl_->processHandle = pi.hProcess;
    impl_->threadHandle = pi.hThread;
    impl_->running = true;
    return true;
}

ptrdiff_t ChildProcess::ReadStdout(void* buffer, size_t maxBytes) {
    if (!impl_->stdoutRead) return 0;
    DWORD bytesRead = 0;
    if (!ReadFile(impl_->stdoutRead, buffer, static_cast<DWORD>(maxBytes), &bytesRead, nullptr)) {
        return 0;
    }
    return static_cast<ptrdiff_t>(bytesRead);
}

ptrdiff_t ChildProcess::ReadStderr(void* buffer, size_t maxBytes) {
    if (!impl_->stderrRead) return 0;
    DWORD bytesRead = 0;
    if (!ReadFile(impl_->stderrRead, buffer, static_cast<DWORD>(maxBytes), &bytesRead, nullptr)) {
        return 0;
    }
    return static_cast<ptrdiff_t>(bytesRead);
}

bool ChildProcess::WriteStdin(const void* buffer, size_t bytes) {
    if (!impl_->stdinWrite) return false;
    const char* ptr = static_cast<const char*>(buffer);
    size_t remaining = bytes;
    while (remaining > 0) {
        DWORD written = 0;
        if (!WriteFile(impl_->stdinWrite, ptr, static_cast<DWORD>(remaining), &written, nullptr)) {
            return false;
        }
        ptr += written;
        remaining -= written;
    }
    return true;
}

void ChildProcess::CloseStdin() {
    if (impl_->stdinWrite) {
        CloseHandle(impl_->stdinWrite);
        impl_->stdinWrite = nullptr;
    }
}

void ChildProcess::Terminate() {
    if (impl_->processHandle && impl_->running) {
        TerminateProcess(impl_->processHandle, 1);
        impl_->running = false;
    }
}

int ChildProcess::Wait() {
    if (!impl_->processHandle) return -1;
    WaitForSingleObject(impl_->processHandle, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(impl_->processHandle, &exitCode);
    impl_->running = false;
    return static_cast<int>(exitCode);
}

bool ChildProcess::IsRunning() const {
    return impl_->running;
}

#else

struct ChildProcess::Impl {
    pid_t pid = -1;
    int stdinWrite = -1;
    int stdoutRead = -1;
    int stderrRead = -1;
    bool running = false;
};

ChildProcess::ChildProcess() : impl_(new Impl()) {}

ChildProcess::~ChildProcess() {
    Terminate();
    CloseStdin();
    if (impl_->stdoutRead >= 0) close(impl_->stdoutRead);
    if (impl_->stderrRead >= 0) close(impl_->stderrRead);
    delete impl_;
}

bool ChildProcess::Start(const std::vector<std::string>& args,
                         const std::string& workingDir,
                         bool pipeStdin,
                         bool pipeStdout,
                         bool pipeStderr) {
    if (args.empty()) return false;

    int inPipe[2] = {-1, -1};
    int outPipe[2] = {-1, -1};
    int errPipe[2] = {-1, -1};

    if (pipeStdin && pipe(inPipe) != 0) return false;
    if (pipeStdout && pipe(outPipe) != 0) return false;
    if (pipeStderr && pipe(errPipe) != 0) return false;

    pid_t pid = fork();
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        if (pipeStdin) {
            dup2(inPipe[0], STDIN_FILENO);
            close(inPipe[0]);
            close(inPipe[1]);
        }
        if (pipeStdout) {
            dup2(outPipe[1], STDOUT_FILENO);
            close(outPipe[0]);
            close(outPipe[1]);
        }
        if (pipeStderr) {
            dup2(errPipe[1], STDERR_FILENO);
            close(errPipe[0]);
            close(errPipe[1]);
        }
        if (!workingDir.empty()) {
            if (chdir(workingDir.c_str()) != 0) _exit(127);
        }

        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& a : args) {
            argv.push_back(const_cast<char*>(a.c_str()));
        }
        argv.push_back(nullptr);

        execvp(argv[0], argv.data());
        _exit(127);
    }

    if (pipeStdin) {
        close(inPipe[0]);
        impl_->stdinWrite = inPipe[1];
    }
    if (pipeStdout) {
        close(outPipe[1]);
        impl_->stdoutRead = outPipe[0];
    }
    if (pipeStderr) {
        close(errPipe[1]);
        impl_->stderrRead = errPipe[0];
    }
    impl_->pid = pid;
    impl_->running = true;
    return true;
}

ptrdiff_t ChildProcess::ReadStdout(void* buffer, size_t maxBytes) {
    if (impl_->stdoutRead < 0) return 0;
    ssize_t n = read(impl_->stdoutRead, buffer, maxBytes);
    return n > 0 ? static_cast<ptrdiff_t>(n) : 0;
}

ptrdiff_t ChildProcess::ReadStderr(void* buffer, size_t maxBytes) {
    if (impl_->stderrRead < 0) return 0;
    ssize_t n = read(impl_->stderrRead, buffer, maxBytes);
    return n > 0 ? static_cast<ptrdiff_t>(n) : 0;
}

bool ChildProcess::WriteStdin(const void* buffer, size_t bytes) {
    if (impl_->stdinWrite < 0) return false;
    const char* ptr = static_cast<const char*>(buffer);
    size_t remaining = bytes;
    while (remaining > 0) {
        ssize_t n = write(impl_->stdinWrite, ptr, remaining);
        if (n <= 0) return false;
        ptr += n;
        remaining -= static_cast<size_t>(n);
    }
    return true;
}

void ChildProcess::CloseStdin() {
    if (impl_->stdinWrite >= 0) {
        close(impl_->stdinWrite);
        impl_->stdinWrite = -1;
    }
}

void ChildProcess::Terminate() {
    if (impl_->pid > 0 && impl_->running) {
        kill(impl_->pid, SIGTERM);
        kill(impl_->pid, SIGKILL);
        impl_->running = false;
    }
}

int ChildProcess::Wait() {
    if (impl_->pid <= 0) return -1;
    int status = 0;
    waitpid(impl_->pid, &status, 0);
    impl_->running = false;
    impl_->pid = -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

bool ChildProcess::IsRunning() const {
    return impl_->running;
}

#endif

ProcessResult ChildProcess::RunCapture(const std::vector<std::string>& args,
                                       const std::string& stdinData,
                                       const std::string& workingDir) {
    ProcessResult res;
    ChildProcess proc;
    bool useStdin = !stdinData.empty();
    if (!proc.Start(args, workingDir, useStdin, true, true)) {
        return res;
    }
    if (useStdin) {
        proc.WriteStdin(stdinData.data(), stdinData.size());
        proc.CloseStdin();
    }

    char buf[8192];
    while (true) {
        ptrdiff_t n = proc.ReadStdout(buf, sizeof(buf));
        if (n <= 0) break;
        res.stdoutData.append(buf, static_cast<size_t>(n));
    }
    while (true) {
        ptrdiff_t n = proc.ReadStderr(buf, sizeof(buf));
        if (n <= 0) break;
        res.stderrData.append(buf, static_cast<size_t>(n));
    }

    res.exitCode = proc.Wait();
    return res;
}

}
