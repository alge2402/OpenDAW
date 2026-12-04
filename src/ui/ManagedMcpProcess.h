#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <string>
#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_LINUX
#include <cerrno>
#include <csignal>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace opendaw::ui
{
// One owned process. Bootstrap data goes over a private inherited channel,
// and closing the parent end requests a graceful shutdown even if the GUI exits.
class ManagedMcpProcess
{
public:
    ManagedMcpProcess() = default;
    ManagedMcpProcess(const ManagedMcpProcess&) = delete;
    ManagedMcpProcess& operator=(const ManagedMcpProcess&) = delete;
    ~ManagedMcpProcess()
    {
        closeInput();
        force();
#if JUCE_WINDOWS
        if (output_) CloseHandle(output_);
        if (process_) CloseHandle(process_);
#elif JUCE_LINUX
        if (connection_ >= 0) ::close(connection_);
#endif
    }

    bool start(const juce::File& program, const std::string& payload)
    {
        if (payload.size() > 12288 || !program.existsAsFile()) return false;
#if JUCE_WINDOWS
        struct Handle
        {
            HANDLE value{};
            ~Handle() { if (value) CloseHandle(value); }
            HANDLE release() { const auto result = value; value = nullptr; return result; }
        };
        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        Handle readInput, writeInput, readOutput, writeOutput;
        if (!CreatePipe(&readInput.value, &writeInput.value, &inherit, 16384) ||
            !CreatePipe(&readOutput.value, &writeOutput.value, &inherit, 16384) ||
            !SetHandleInformation(writeInput.value, HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(readOutput.value, HANDLE_FLAG_INHERIT, 0)) return false;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        if (!bytes) return false;
        std::vector<std::byte> memory(bytes);
        auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
        if (!InitializeProcThreadAttributeList(attributes, 1, 0, &bytes)) return false;
        struct Cleanup
        {
            LPPROC_THREAD_ATTRIBUTE_LIST list;
            ~Cleanup() { DeleteProcThreadAttributeList(list); }
        } cleanup{attributes};
        HANDLE handles[]{readInput.value, writeOutput.value};
        if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                       sizeof(handles), nullptr, nullptr)) return false;
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = readInput.value;
        startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = writeOutput.value;
        startup.lpAttributeList = attributes;
        PROCESS_INFORMATION info{};
        const auto exe = program.getFullPathName();
        auto command = std::wstring(L"\"") + exe.toWideCharPointer() + L"\" --managed";
        if (!CreateProcessW(exe.toWideCharPointer(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &info)) return false;
        CloseHandle(info.hThread);
        process_ = info.hProcess;
        input_ = writeInput.release();
        output_ = readOutput.release();
        DWORD written = 0;
        return WriteFile(input_, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr)
               && written == payload.size();
#elif JUCE_LINUX
        int ends[2]{-1,-1};
        if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) != 0) return false;
        struct End { int value; ~End() { if (value >= 0) ::close(value); } } parent{ends[0]}, child{ends[1]};
        if (parent.value <= STDERR_FILENO || child.value <= STDERR_FILENO) return false;
        posix_spawn_file_actions_t actions;
        if (posix_spawn_file_actions_init(&actions)) return false;
        struct Cleanup
        {
            posix_spawn_file_actions_t& actions;
            ~Cleanup() { posix_spawn_file_actions_destroy(&actions); }
        } cleanup{actions};
        for (const int destination : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO})
            if (posix_spawn_file_actions_adddup2(&actions, child.value, destination)) return false;
        if (posix_spawn_file_actions_addclose(&actions, child.value) ||
            posix_spawn_file_actions_addclose(&actions, parent.value)) return false;
        auto exe = program.getFullPathName().toStdString();
        char managed[] = "--managed";
        char* argv[]{exe.data(), managed, nullptr};
        if (posix_spawn(&pid_, exe.c_str(), &actions, nullptr, argv, environ)) { pid_ = -1; return false; }
        connection_ = parent.value;
        parent.value = -1;
        std::size_t sent = 0;
        while (sent < payload.size())
        {
            const auto used = ::send(connection_, payload.data() + sent, payload.size() - sent, MSG_NOSIGNAL);
            if (used < 0 && errno == EINTR) continue;
            if (used <= 0) return false;
            sent += static_cast<std::size_t>(used);
        }
        return true;
#else
        juce::ignoreUnused(program, payload);
        return false;
#endif
    }

    void closeInput()
    {
#if JUCE_WINDOWS
        if (input_) { CloseHandle(input_); input_ = nullptr; }
#elif JUCE_LINUX
        if (connection_ >= 0) ::shutdown(connection_, SHUT_WR);
#endif
    }

    bool running()
    {
#if JUCE_WINDOWS
        return process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT;
#elif JUCE_LINUX
        if (pid_ <= 0) return false;
        const auto result = ::waitpid(pid_, nullptr, WNOHANG);
        if (result == 0 || (result < 0 && errno == EINTR)) return true;
        pid_ = -1;
        return false;
#else
        return false;
#endif
    }

    void force()
    {
        if (!running()) return;
#if JUCE_WINDOWS
        TerminateProcess(process_, 90);
        WaitForSingleObject(process_, 1000);
#elif JUCE_LINUX
        ::kill(pid_, SIGKILL);
        while (::waitpid(pid_, nullptr, 0) == -1 && errno == EINTR) {}
        pid_ = -1;
#endif
    }

    void read(std::string& output)
    {
        std::array<char, 1024> buffer{};
#if JUCE_WINDOWS
        DWORD available = 0, count = 0;
        if (output_ && PeekNamedPipe(output_, nullptr, 0, nullptr, &available, nullptr) && available &&
            ReadFile(output_, buffer.data(), juce::jmin<DWORD>(available, static_cast<DWORD>(buffer.size())),
                     &count, nullptr))
            output.append(buffer.data(), count);
#elif JUCE_LINUX
        if (connection_ < 0) return;
        const auto count = ::recv(connection_, buffer.data(), buffer.size(), MSG_DONTWAIT);
        if (count > 0) output.append(buffer.data(), static_cast<std::size_t>(count));
#endif
    }
private:
#if JUCE_WINDOWS
    HANDLE process_{}, input_{}, output_{};
#elif JUCE_LINUX
    pid_t pid_ = -1;
    int connection_ = -1;
#endif
};
}
