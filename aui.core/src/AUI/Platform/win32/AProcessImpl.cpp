/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

//
// Created by alex2 on 31.10.2020.
//

#include <range/v3/numeric/accumulate.hpp>
#include <AUI/Platform/AProcess.h>
#include "AUI/IO/AFileOutputStream.h"
#include "WinIoCompletionPort.h"
#include "WinIoAsync.h"
#include <windows.h>
#include <AUI/Traits/memory.h>
#include <AUI/Logging/ALogger.h>
#include <psapi.h>
#include <AUI/Util/kAUI.h>
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <map>
#include <memory>
#include <vector>
#include <AUI/IO/AFileInputStream.h>
#include <AUI/Util/ATokenizer.h>
#include <AUI/Platform/Pipe.h>
#include <AUI/Platform/PipeInputStream.h>
#include <AUI/Platform/PipeOutputStream.h>
#include <AUI/Platform/ErrorToException.h>
#include <Shlwapi.h>

AOptional<AString> AProcess::getEnvironmentVariable(AStringView name) {
    const auto wideName = aui::win32::toWchar(name);
    std::wstring value;
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        const auto length = GetEnvironmentVariableW(wideName.c_str(), value.data(), static_cast<DWORD>(value.size()));
        if (length == 0) {
            if (GetLastError() != ERROR_SUCCESS) {
                return std::nullopt;
            }
            return AString {};
        }
        if (length < value.size()) {
            return AString(reinterpret_cast<const char16_t*>(value.data()), length);
        }
        // The required size includes the terminator and can grow between calls.
        value.resize(length);
    }
}

void AProcess::executeAsAdministrator(const AString& applicationFile, const AString& args, const APath& workingDirectory) {
    auto fileU16 = aui::win32::toWchar(applicationFile);
    auto paramsU16 = aui::win32::toWchar(args);
    auto dirU16 = aui::win32::toWchar(workingDirectory);

    SHELLEXECUTEINFO sei = { sizeof(sei) };


    sei.lpVerb = L"runas";
    sei.lpFile = fileU16.c_str();
    sei.lpParameters = paramsU16.c_str();
    sei.lpDirectory = dirU16.c_str();
    sei.hwnd = NULL;
    sei.nShow = SW_NORMAL;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;

    if (!ShellExecuteEx(&sei)) {
        AString message = "Could not create process as admin " + applicationFile;
        if (!args.empty())
            message += " with args " + args;
        if (!workingDirectory.empty())
            message += " in " + workingDirectory;
        throw AProcessException(message);
    }
}


class AOtherProcess: public AProcess {
private:
    HANDLE mHandle = 0;

public:
    AOtherProcess(HANDLE handle) : mHandle(handle) {}

    ~AOtherProcess() {
        if (mHandle) {
            CloseHandle(mHandle);
        }
    }

    APath getPathToExecutable() override {
        AByteBuffer u16result;
        u16result.resize(0x1000 * sizeof(char16_t));
        u16result.resize(GetModuleFileNameEx(mHandle, nullptr, reinterpret_cast<wchar_t*>(u16result.data()), 0x1000) * 2);
        APath result(reinterpret_cast<const char16_t*>(u16result.data()), u16result.size() / 2);
        result.replaceAll('\\', '/');
        return result;
    }

    int waitForExitCode() override {
        int r = WaitForSingleObject(mHandle, INFINITE);
        AUI_ASSERT(r != WAIT_FAILED);
        DWORD exitCode;
        r = GetExitCodeProcess(mHandle, &exitCode);
        AUI_ASSERT(r && exitCode != STILL_ACTIVE);
        return exitCode;
    }

    APath getModuleName() override {
        return getPathToExecutable().filename();
    }

    uint32_t getPid() const noexcept override {
        return GetProcessId(mHandle);
    }
    size_t processMemory() const override { 
        PROCESS_MEMORY_COUNTERS info;
        GetProcessMemoryInfo(mHandle, &info, sizeof(info));
        return (size_t)info.WorkingSetSize; 
    }
    
};

AVector<_<AProcess>> AProcess::all() {
    // get the list of process identifiers.
    DWORD pids[4096], processCountInBytes, processCount;
    unsigned int i;

    if (!EnumProcesses(pids, sizeof(pids), &processCountInBytes))
    {
        throw AException("could not retrieve process data");
    }


    // calculate how many process identifiers were returned.
    processCount = processCountInBytes / sizeof(DWORD);

    AVector<_<AProcess>> result;
    for ( i = 0; i < processCount; i++ )
    {
        if(pids[i] != 0 )
        {
            if (auto p = fromPid(pids[i])) {
                result << p;
            }
        }
    }

    return result;
}

_<AProcess> AProcess::self() {
    return _new<AOtherProcess>(GetCurrentProcess());
}

void AChildProcess::run(ASubProcessExecutionFlags flags) {
    STARTUPINFOEX startupInfoEx;
    aui::zero(startupInfoEx);
    auto& startupInfo = startupInfoEx.StartupInfo;

    bool mergeStdoutStderr = bool(flags & ASubProcessExecutionFlags::MERGE_STDOUT_STDERR);
    bool tieStdout = bool(flags & ASubProcessExecutionFlags::TIE_STDOUT);
    bool tieStderr = bool(flags & ASubProcessExecutionFlags::TIE_STDERR);

    Pipe pipeStdin;
    Pipe pipeStdout;
    Pipe pipeStderr;


    if (tieStderr) {
        startupInfo.hStdError = mergeStdoutStderr ?
                GetStdHandle(STD_OUTPUT_HANDLE) : GetStdHandle(STD_ERROR_HANDLE);
    }
    else {
        startupInfo.hStdError = mergeStdoutStderr ? pipeStdout.in() : pipeStderr.in();
    }
    if (tieStdout) {
        startupInfo.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    }
    else {
        startupInfo.hStdOutput = pipeStdout.in();
    }
    startupInfo.hStdInput = pipeStdin.out();

    auto openOutput = [](const APath& path) {
        SECURITY_ATTRIBUTES attributes { .nLength = sizeof(attributes), .bInheritHandle = true };
        HANDLE handle = CreateFile(aui::win32::toWchar(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   &attributes, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            throw AProcessException("can't open {}: {}"_format(path, aui::impl::formatSystemError().description));
        }
        return std::unique_ptr<void, decltype(&CloseHandle)>(handle, &CloseHandle);
    };
    std::unique_ptr<void, decltype(&CloseHandle)> stdoutFile(nullptr, &CloseHandle);
    std::unique_ptr<void, decltype(&CloseHandle)> stderrFile(nullptr, &CloseHandle);
    if (!mInfo.stdOutFile.empty()) {
        stdoutFile = openOutput(mInfo.stdOutFile);
        startupInfo.hStdOutput = stdoutFile.get();
    }
    if (!mInfo.stdErrFile.empty()) {
        stderrFile = openOutput(mInfo.stdErrFile);
        startupInfo.hStdError = stderrFile.get();
    }
    startupInfo.dwFlags = STARTF_USESTDHANDLES;
    startupInfo.cb = sizeof(startupInfo);

    for (auto handle : {pipeStdout.out(), pipeStderr.out(), pipeStdin.in() }) {
        if (!SetHandleInformation(handle, HANDLE_FLAG_INHERIT, 0)) {
            AUI_ASSERT((!"SetHandleInformation failed"));
        }
    }

    mStdoutAsync.init(pipeStdout.stealOut(), [&](const AByteBuffer& buffer) {
        if (buffer.size() > 0 && bool(stdOut)) {
            emit stdOut(buffer);
        }
    });

    // argv[0] with native separators: some programs parse their own path out of the command line, and cmd.exe takes
    // the slashes of "C:/Windows/system32/cmd.exe" for switches ("The filename ... syntax is incorrect")
    auto args = "\"" + AString(mInfo.executable).replacedAll("/", "\\") + "\" " + std::visit(aui::lambda_overloaded {
        [](const ArgSingleString& single) {
            return single.arg;
        },
        [](const ArgStringList& list) {
            if (!list.win32WrapWhitespaceArgumentsWithQuots) {
                return list.list.join(' ');
            }
            AString result;
            result.reserve(list.list.size() + ranges::accumulate(list.list, size_t(0), std::plus<>{}, [](const AString& s) { return s.length(); }));
            for (const auto& i : list.list) {
                if (!result.empty()) {
                    result += " ";
                }
                if (i.contains(' ')) {
                    result += "\"";
                    result += i.replacedAll("\"", "\\\"");
                    result += "\"";
                } else {
                    result += i;
                }
            }
            return result;
        },
    }, mInfo.args);

    int creationFlags = 0;
    if (bool(flags & ASubProcessExecutionFlags::DETACHED)) {
        creationFlags |= DETACHED_PROCESS;
    }

    // block of "NAME=value\0" strings terminated by an extra \0, sorted by name as CreateProcess recommends.
    std::wstring environmentBlock;
    if (!mInfo.environment.empty() || !mInfo.inheritEnvironment) {
        std::map<std::wstring, std::wstring> entries;   // upper-cased name (names are case-insensitive) -> NAME=value
        auto add = [&](std::wstring_view name, std::wstring_view value) {
            std::wstring key(name);
            for (auto& c : key) {
                c = static_cast<wchar_t>(std::towupper(c));
            }
            entries[std::move(key)] = std::wstring(name) + L"=" + std::wstring(value);
        };
        if (mInfo.inheritEnvironment) {
            if (LPWCH inherited = GetEnvironmentStringsW()) {
                for (const wchar_t* p = inherited; *p; p += std::wcslen(p) + 1) {
                    std::wstring_view entry = p;
                    // skip the leading '=' of the hidden per-drive variables (=C:=C:\)
                    if (auto eq = entry.find(L'=', 1); eq != std::wstring_view::npos) {
                        add(entry.substr(0, eq), entry.substr(eq + 1));
                    }
                }
                FreeEnvironmentStringsW(inherited);
            }
        }
        for (const auto& [name, value] : mInfo.environment) {
            add(aui::win32::toWchar(name), aui::win32::toWchar(value));
        }
        for (const auto& [_, entry] : entries) {
            environmentBlock += entry;
            environmentBlock.push_back(L'\0');
        }
        environmentBlock.push_back(L'\0');
        if (entries.empty()) {
            environmentBlock.push_back(L'\0');
        }
        creationFlags |= CREATE_UNICODE_ENVIRONMENT;
    }

    // with the output in files the child is usually meant to outlive this process, so it must not inherit anything else:
    // holding a stdout of the parent keeps whoever reads that stdout waiting for the child
    AByteBuffer attributeList;
    std::vector<HANDLE> inheritedHandles;
    if (stdoutFile || stderrFile) {
        for (HANDLE handle : { startupInfo.hStdInput, startupInfo.hStdOutput, startupInfo.hStdError }) {
            DWORD handleFlags = 0;
            if (GetHandleInformation(handle, &handleFlags) && (handleFlags & HANDLE_FLAG_INHERIT) &&
                std::find(inheritedHandles.begin(), inheritedHandles.end(), handle) == inheritedHandles.end()) {
                inheritedHandles.push_back(handle);
            }
        }
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        attributeList.resize(size);
        startupInfoEx.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeList.data());
        if (!InitializeProcThreadAttributeList(startupInfoEx.lpAttributeList, 1, 0, &size) ||
            !UpdateProcThreadAttribute(startupInfoEx.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       inheritedHandles.data(), inheritedHandles.size() * sizeof(HANDLE), nullptr,
                                       nullptr)) {
            throw AProcessException("can't set up handles of the child: " + aui::impl::formatSystemError().description);
        }
        creationFlags |= EXTENDED_STARTUPINFO_PRESENT;
        startupInfo.cb = sizeof(startupInfoEx);
    }
    AUI_DEFER {
        if (startupInfoEx.lpAttributeList) {
            DeleteProcThreadAttributeList(startupInfoEx.lpAttributeList);
        }
    };

    auto wExecutable = aui::win32::toWchar(mInfo.executable);
    auto wArgs = aui::win32::toWchar(args);
    auto wWorkDir = aui::win32::toWchar(mInfo.workDir);
    if (!CreateProcess(wExecutable.data(),
                       wArgs.data(),
                       nullptr,
                       nullptr,
                       true,
                       creationFlags,
                       environmentBlock.empty() ? nullptr : environmentBlock.data(),
                       mInfo.workDir.empty() ? nullptr : wWorkDir.data(),
                       &startupInfo,
                       &mProcessInformation)) {
        AString message = "Could not create process " + mInfo.executable;
        if (!args.empty())
            message += " with args " + args;
        if (!mInfo.workDir.empty())
            message += " in " + mInfo.workDir;
        message += ": " + aui::impl::formatSystemError().description;
        throw AProcessException(message);
    }
    mExitEvent.registerWaitForSingleObject(mProcessInformation.hProcess, [&] {
        assert(("process already finished; os signaled process termination second time",
                !isFinished()));
        DWORD exitCode;
        int r = GetExitCodeProcess(mProcessInformation.hProcess, &exitCode);
        AUI_ASSERT(r && r != STILL_ACTIVE);
        mExitCodeResolver->supplyValue(exitCode);
        emit finished;
    }, INFINITE, WT_EXECUTEDEFAULT | WT_EXECUTEONLYONCE);



    /*
    // setup pipe event handlers
    if (mergeStdoutStderr) {
        mStdOutEvent.registerWaitForSingleObject(pipeStdout.out(), [this] {
            emit readyReadStdOut;
            emit readyReadStdErr;
        });
    } else {
        mStdOutEvent.registerWaitForSingleObject(pipeStdout.out(), [this] {
            emit readyReadStdOut;
        });
        mStdErrEvent.registerWaitForSingleObject(pipeStderr.out(), [this] {
            emit readyReadStdErr;
        });
    }*/

    // close subprocess' side of pipes otherwise ReadFile of PipeInputStream would block the thread
    pipeStdout.closeIn();
    pipeStderr.closeIn();
    pipeStdin.closeOut();

    mStdInStream = _new<Pipe>(std::move(pipeStdin));
}


int AChildProcess::waitForExitCode() {
    return *mExitCode;
}

AChildProcess::~AChildProcess() = default;

_<AProcess> AProcess::fromPid(uint32_t pid) {
    auto handle = OpenProcess( PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | SYNCHRONIZE, false, pid);
    if (handle) {
        DWORD exitCode;
        GetExitCodeProcess(handle, &exitCode);
        if (exitCode == STILL_ACTIVE) {
            return _new<AOtherProcess>(handle);
        }
        CloseHandle(handle);
    }
    return nullptr;
}

uint32_t AChildProcess::getPid() const noexcept {
    return mProcessInformation.dwProcessId;
}

size_t AChildProcess::processMemory() const {
    PROCESS_MEMORY_COUNTERS info;
    GetProcessMemoryInfo(mProcessInformation.hProcess, &info, sizeof(info));
    return (size_t)info.WorkingSetSize; 
}


void AProcess::terminate() const noexcept { kill(); }

void AProcess::kill() const noexcept {
    auto process = OpenProcess(PROCESS_TERMINATE, false, getPid());
    TerminateProcess(process, 1);
    CloseHandle(process);
}
