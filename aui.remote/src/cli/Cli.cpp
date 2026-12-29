#include "Cli.h"

#include <chrono>
#include <iostream>
#include <thread>

#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Image/AImage.h>
#include <AUI/Platform/AProcess.h>

#include "Attach.h"
#include "ImageCompare.h"
#include "TreeText.h"
#include "network/KeyStore.h"
#include "network/Pairing.h"
#include "network/RpcClient.h"

using namespace std::chrono_literals;

namespace aui_remote::cli {

namespace {

AJson toJson(const AppInfo& app, bool paired) {
    AJson argv = AJson::Array {};
    for (const auto& a : app.argv) {
        argv.push_back(a);
    }
    return AJson {
        { "pid", int(app.pid) },
        { "port", int(app.port) },
        { "host", app.host },
        { "remote", app.remote },
        { "exe", app.exe },
        { "argv", std::move(argv) },
        { "cwd", app.cwd },
        { "scheme", app.scheme },
        { "certSha256", app.certSha256 },
        { "supported", app.isSupported() },
        { "startedAt", app.startedAt },
        { "paired", paired },
    };
}

RpcError clientError(AString message, AString hint, AJson extra = {}) {
    AJson data = extra.isObject() ? extra : AJson(AJson::Object {});
    data["hint"] = std::move(hint);
    return RpcError(rpc_code::CLIENT_ERROR, std::move(message), std::move(data));
}

void print(const AJson& json) { std::cout << AJson::toString(json).toStdString() << std::endl; }

void note(const AString& text) { std::cerr << text.toStdString() << std::endl; }

AppInfo appByPid(std::uint32_t pid, const Directories& directories) {
    auto apps = discovery::list(directories.discovery);
    for (const auto& app : apps) {
        if (app.pid == pid) {
            return app;
        }
    }
    AJson candidates = AJson::Array {};
    for (const auto& app : apps) {
        candidates.push_back(int(app.pid));
    }
    throw clientError(
        "no running application with a remote agent has pid {}"_format(pid),
        "run `aui-remote cli list` to see the running applications", AJson { { "candidates", candidates } });
}

std::uint32_t pidArgument(const ParsedArgs& args) {
    AOptional<AString> text = args.get("pid");
    if (!text && !args.positional.empty()) {
        text = args.positional[0];
    }
    if (!text) {
        throw ArgsError("a pid is required: aui-remote cli {} <pid>"_format(args.command));
    }
    auto pid = text->toUInt();
    if (!pid) {
        throw ArgsError("pid must be a number, got '{}'"_format(*text));
    }
    return *pid;
}

/// Applications to choose from: local ones are checked by pid, attached ones by whether they answer.
AVector<AppInfo> runningApps(const Directories& directories) {
    auto apps = discovery::list(directories.discovery);
    apps.removeIf([&](const AppInfo& app) {
        if (!app.remote || isAgentReachable(app)) {
            return false;
        }
        if (app.forwarderPid != 0) {
            discovery::terminateProcess(app.forwarderPid);
        }
        discovery::forget(app.pid, directories.discovery);
        return true;
    });
    return apps;
}

AJson doList(const Directories& directories) {
    auto apps = runningApps(directories);
    KeyStore store(directories.keys);
    store.pruneExcept(apps);
    AJson result = AJson::Array {};
    for (const auto& app : apps) {
        result.push_back(toJson(app, store.load(app).hasValue()));
    }
    return AJson { { "apps", std::move(result) } };
}

AJson doPair(const ParsedArgs& args, const Directories& directories) {
    const auto app = appByPid(pidArgument(args), directories);
    KeyStore store(directories.keys);
    if (auto key = store.load(app)) {
        try {
            RpcClient::forApp(app, *key).call("session.hello");
            note("Already paired with {}, no code is needed."_format(app.displayName()));
            return AJson { { "paired", true }, { "alreadyPaired", true }, { "pid", int(app.pid) } };
        } catch (const RpcError& e) {
            if (e.code() != rpc_code::UNAUTHORIZED) {
                throw;
            }
            store.remove(app);   // the application has forgotten this client
        }
    }
    if (auto code = args.get("code")) {
        const auto result = pairing::confirm(app, *code, store);
        AJson json { { "paired", true }, { "pid", int(app.pid) }, { "remembered", result.remembered } };
        if (result.remembered) {
            json["hint"] = "pairing is a one-time procedure: no code is needed again, even after the application restarts";
        } else if (result.connectionOnly) {
            json["hint"] = "the application asks for a code on every connection (AUI_REMOTE_PAIRING=always) and every CLI "
                         "command is a connection of its own: drive it from the GUI, or restart it with another policy";
        } else {
            json["hint"] = "the application does not remember clients: pair again after it restarts";
        }
        return json;
    }
    RpcClient::forApp(app, "").call("pair.begin");
    note("The window of {} shows a 6-digit code. Finish with: aui-remote cli pair {} --code <code>"_format(
        app.displayName(), app.pid));
    return AJson {
        { "pending", true },
        { "pid", int(app.pid) },
        { "hint", "read the 6-digit code from the application window (or its log), then run: aui-remote cli pair {} "
                  "--code <code>"_format(app.pid) },
    };
}

AJson doCompare(const ParsedArgs& args) {
    if (args.positional.size() < 2) {
        throw ArgsError("usage: aui-remote cli compare <a.png> <b.png> [--threshold 0..255]");
    }
    auto load = [](const AString& path) {
        auto image = AImage::fromFile(path);
        if (!image) {
            throw clientError("can't read the image " + path, "check the path and that it is a PNG, JPEG or BMP");
        }
        return image;
    };
    auto a = load(args.positional[0]);
    auto b = load(args.positional[1]);
    const auto diff = compareImages(*a, *b, args.getInt("threshold").valueOr(0));
    AJson result = AJson {
        { "identical", !diff.sizeMismatch && diff.differentPixels == 0 },
        { "sizeMismatch", diff.sizeMismatch },
        { "diffPercent", diff.percent() },
        { "differentPixels", int(diff.differentPixels) },
        { "totalPixels", int(diff.totalPixels) },
    };
    if (diff.sizeMismatch) {
        result["a"] = AJson { { "width", int(a->width()) }, { "height", int(a->height()) } };
        result["b"] = AJson { { "width", int(b->width()) }, { "height", int(b->height()) } };
    }
    return result;
}

AString tail(const APath& file, std::size_t bytes = 2000) {
    std::ifstream in(file.toStdString(), std::ios::binary | std::ios::ate);
    if (!in) {
        return {};
    }
    const auto size = std::size_t(in.tellg());
    in.seekg(size > bytes ? size - bytes : 0);
    std::string result((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return AString::fromUtf8(result);
}

/**
 * @return path to the executable like a shell would find it: relative to the working directory of the child, or by name
 * in PATH
 */
APath resolveExecutable(const APath& exe, const APath& workDir) {
    const auto inWorkDir = exe.isAbsolute() || workDir.empty() ? exe : workDir / exe;
    if (inWorkDir.isRegularFileExists()) {
        return inWorkDir.absolute();
    }
    if (auto found = APath::find(exe, {}, APathFinder::USE_SYSTEM_PATHS); !found.empty()) {
        return found.first();
    }
    throw clientError("no such executable: " + exe, "check the path after `--`");
}

AJson doLaunch(const ParsedArgs& args, const Directories& directories) {
    if (args.rest.empty()) {
        throw ArgsError("usage: aui-remote cli launch [--cwd dir] [--env K=V]... [--timeout seconds] -- <exe> [args]");
    }
    const auto key = KeyStore::generateKey();

    AMap<AString, AString> environment = { { "AUI_REMOTE_KEY", key } };
    for (const auto& kv : args.getAll("env")) {
        auto eq = kv.find('=');
        if (eq == AString::NPOS || eq == 0) {
            throw ArgsError("--env expects NAME=VALUE, got '{}'"_format(kv));
        }
        environment[kv.substr(0, eq)] = kv.substr(eq + 1);
    }

    const auto logsFolder = APath::getDefaultPath(APath::TEMP) / "aui-remote";
    logsFolder.makeDirs();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
    const auto stdoutPath = logsFolder / "launch-{}-stdout.txt"_format(stamp);
    const auto stderrPath = logsFolder / "launch-{}-stderr.txt"_format(stamp);

    AProcess::ProcessCreationInfo info;
    info.environment = std::move(environment);
    if (auto cwd = args.get("cwd")) {
        info.workDir = *cwd;
    }
    info.executable = resolveExecutable(args.rest[0], info.workDir);
    info.args = AProcess::ArgStringList { AStringVector(args.rest.begin() + 1, args.rest.end()) };
    info.stdOutFile = stdoutPath;
    info.stdErrFile = stderrPath;

    auto process = AProcess::create(std::move(info));
    process->run(ASubProcessExecutionFlags::DETACHED);
    const auto appPid = process->getPid();

    const auto timeout = std::chrono::seconds(args.getInt("timeout").valueOr(30));
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (auto app = discovery::find(appPid, directories.discovery)) {
            KeyStore(directories.keys).storeSession(*app, key);
            return AJson {
                { "pid", int(appPid) },
                { "port", int(app->port) },
                { "stdout", stdoutPath.toStdString() },
                { "stderr", stderrPath.toStdString() },
            };
        }
        if (!discovery::isProcessAlive(appPid)) {
            throw clientError(
                "the application exited before the remote agent started",
                "check that it links aui::dev_extras, calls ARemoteDebug::start() and the executable path is right",
                AJson { { "stderrTail", tail(stderrPath) }, { "stderr", stderrPath.toStdString() } });
        }
        std::this_thread::sleep_for(100ms);
    }
    discovery::terminateProcess(appPid);
    throw clientError(
        "the remote agent did not start in {} s"_format(timeout.count()),
        "the application was stopped; no discovery file appeared, does it link aui::dev_extras and call ARemoteDebug::start()?",
        AJson { { "pid", int(appPid) }, { "stderr", stderrPath.toStdString() } });
}

AJson doStop(const ParsedArgs& args, const Directories& directories) {
    const auto pid = pidArgument(args);
    if (!discovery::isProcessAlive(pid)) {
        throw clientError("no process with pid {}"_format(pid), "run `aui-remote cli list`");
    }
    if (!discovery::terminateProcess(pid)) {
        throw clientError("can't stop the process {}"_format(pid), "stop it manually");
    }
    return AJson { { "stopped", true }, { "pid", int(pid) } };
}

/// A screenshot of an application on another machine arrives in the answer: it is saved here, where the caller can read it.
AJson saveInlineScreenshot(AJson result, const AppInfo& app) {
    const auto data = result.containsOpt("data");
    if (!data || !data->isString()) {
        return result;
    }
    const auto folder = APath::getDefaultPath(APath::TEMP) / "aui-remote";
    folder.makeDirs();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
    const auto path = folder / "screenshot-{}-{}.png"_format(app.pid, stamp);
    const auto png = AByteBuffer::fromBase64String(data->asString());
    AFileOutputStream(path).write(png.data(), png.size());
    result.asObject().removeIf([](const auto& entry) { return entry.first == "data"; });
    result["path"] = path.toStdString();
    return result;
}

AJson doRemoteCommand(const ParsedArgs& args, CommandRequest request, const Directories& directories) {
    auto app = selectApp(args, runningApps(directories));
    if (app.remote && request.method == "screenshot") {
        request.params["inline"] = true;
    }
    auto key = KeyStore(directories.keys).load(app);
    if (!key) {
        throw RpcError(
            rpc_code::UNAUTHORIZED, "not paired with {}"_format(app.displayName()),
            AJson { { "hint", "run `aui-remote cli pair {}` and enter the code shown by the application"_format(
                                  app.pid) } });
    }
    try {
        auto result = RpcClient::forApp(app, *key).call(request.method, request.params, request.timeout);
        return app.remote && request.method == "screenshot" ? saveInlineScreenshot(std::move(result), app) : result;
    } catch (const RpcError& e) {
        if (e.code() == rpc_code::UNAUTHORIZED) {
            // the application does not know this key anymore (it asks for the code after a restart, or every time)
            KeyStore(directories.keys).remove(app);
            throw RpcError(e.code(), "{} no longer trusts this client"_format(app.displayName()),
                           AJson { { "hint", "run `aui-remote cli pair {}` and enter the code shown by the "
                                             "application"_format(app.pid) } });
        }
        throw;
    }
}

}   // namespace

Directories Directories::standard() { return { discovery::defaultDirectory(), KeyStore::defaultDirectory() }; }

AppInfo selectApp(const ParsedArgs& args, const AVector<AppInfo>& apps) {
    auto describeAll = [&] {
        AJson candidates = AJson::Array {};
        for (const auto& app : apps) {
            candidates.push_back(toJson(app, false));
        }
        return AJson { { "candidates", std::move(candidates) } };
    };
    if (auto pid = args.get("pid")) {
        auto n = pid->toUInt();
        if (!n) {
            throw ArgsError("--pid must be a number, got '{}'"_format(*pid));
        }
        for (const auto& app : apps) {
            if (app.pid == *n) {
                return app;
            }
        }
        throw clientError("no running application with a remote agent has pid {}"_format(*n),
                          "pick one of data.candidates", describeAll());
    }
    if (apps.empty()) {
        throw clientError("no application with a remote agent is running",
                          "start one with `aui-remote cli launch -- <exe>`; it must call ARemoteDebug::start()");
    }
    if (apps.size() > 1) {
        throw clientError("several applications are running, choose one with --pid N",
                          "pick one of data.candidates", describeAll());
    }
    return apps.first();
}

int run(const AStringVector& args, const Directories& directories) {
    try {
        auto parsed = ParsedArgs::parse(args);
        if (parsed.command.empty() || parsed.command == "help" || parsed.has("help")) {
            AJson commands = AJson::Array {};
            for (const auto& command : commandHelp()) {
                note(command.usage + "\n    " + command.purpose);
                commands.push_back(AJson { { "usage", command.usage }, { "purpose", command.purpose } });
            }
            print(AJson { { "commands", std::move(commands) } });
            return parsed.command.empty() ? 2 : 0;
        }
        AJson result;
        if (parsed.command == "list") {
            result = doList(directories);
        } else if (parsed.command == "pair") {
            result = doPair(parsed, directories);
        } else if (parsed.command == "launch") {
            result = doLaunch(parsed, directories);
        } else if (parsed.command == "attach") {
            result = doAttach(parsed, directories);
        } else if (parsed.command == "detach") {
            result = doDetach(parsed, directories);
        } else if (parsed.command == "stop") {
            result = doStop(parsed, directories);
        } else if (parsed.command == "compare") {
            result = doCompare(parsed);
        } else if (auto request = buildRequest(parsed)) {
            result = doRemoteCommand(parsed, *request, directories);
        } else {
            throw ArgsError("unknown command '{}'; commands: {}"_format(parsed.command, commandNames().join(' ')));
        }
        if (parsed.command == "tree" && !parsed.has("json") && !parsed.has("inspector")) {
            // for a neural network the JSON is mostly noise: print the compact text
            std::cout << renderTreeText(result).toStdString() << std::flush;
        } else {
            print(result);
        }
        return 0;
    } catch (const ArgsError& e) {
        print(AJson { { "error", RpcError(-32602, e.getMessage(), AJson { { "hint", "see the usage in the message" } })
                                     .toJson() } });
        return 2;
    } catch (const RpcError& e) {
        print(AJson { { "error", e.toJson() } });
        return 1;
    } catch (const AException& e) {
        print(AJson { { "error", RpcError(rpc_code::CLIENT_ERROR, e.getMessage()).toJson() } });
        return 1;
    }
}

AOptional<int> tryRun(const AStringVector& args) {
    if (args.size() < 2 || args[1] != "cli") {
        return std::nullopt;
    }
    return run(AStringVector(args.begin() + 2, args.end()));
}

}   // namespace aui_remote::cli
