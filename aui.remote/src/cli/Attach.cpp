#include "Attach.h"

#include <AUI/Common/AException.h>
#include <AUI/IO/AFileInputStream.h>
#include <AUI/Network/ATcpServerSocket.h>
#include <AUI/Platform/AProcess.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <thread>

#include "network/RpcClient.h"

using namespace std::chrono_literals;

namespace aui_remote::cli {

namespace {

constexpr auto LOGCAT_TAG = "ARemoteDebug";
constexpr std::chrono::seconds TOOL_TIMEOUT = 20s;

RpcError error(AString message, AString hint) {
    return RpcError(rpc_code::CLIENT_ERROR, std::move(message), AJson { { "hint", std::move(hint) } });
}

APath findAdb(const ParsedArgs& args) {
    if (auto path = args.get("adb-path")) {
        return *path;
    }
    if (const char* adb = std::getenv("ADB")) {
        return adb;
    }
    for (const char* sdk : { "ANDROID_HOME", "ANDROID_SDK_ROOT" }) {
        if (const char* root = std::getenv(sdk)) {
            if (const auto adb = APath(root) / "platform-tools" / "adb"; adb.isRegularFileExists()) {
                return adb;
            }
        }
    }
    if (auto found = APath::find("adb", {}, APathFinder::USE_SYSTEM_PATHS); !found.empty()) {
        return found.first();
    }
    throw error("adb is not found", "pass --adb-path, set ADB or ANDROID_HOME, or put adb into PATH");
}

/// A tool of libimobiledevice (`iproxy`, `afcclient`, `idevice_id`): `--<name>-path` or PATH.
APath findIdeviceTool(const ParsedArgs& args, const char* name) {
    if (auto path = args.get("{}-path"_format(name))) {
        return *path;
    }
    if (auto found = APath::find(name, {}, APathFinder::USE_SYSTEM_PATHS); !found.empty()) {
        return found.first();
    }
    throw error("{} is not found"_format(name),
                "install libimobiledevice (`brew install libimobiledevice`, `apt install libimobiledevice-utils "
                "libusbmuxd-tools`) or pass --{}-path"_format(name));
}

/// adb ends its lines with \n (\r\n on Windows), which AString::trim leaves.
AString trimmed(const AString& text) {
    constexpr auto SPACES = " \t\r\n";
    const auto string = text.toStdString();
    const auto first = string.find_first_not_of(SPACES);
    if (first == std::string::npos) {
        return {};
    }
    return AString::fromUtf8(string.substr(first, string.find_last_not_of(SPACES) - first + 1));
}

/// Runs `<executable> <arguments>` and returns what it printed: stdout, then stderr (afcclient reports some errors in
/// one, some in the other).
AString runTool(const APath& executable, AStringVector arguments, const AString& hint) {
    const auto name = AString(executable.filenameWithoutExtension());
    const auto output = APath::getDefaultPath(APath::TEMP) / "aui-remote" / (name + "-stdout.txt");
    const auto errors = APath::getDefaultPath(APath::TEMP) / "aui-remote" / (name + "-stderr.txt");
    output.parent().makeDirs();
    const auto commandLine = arguments.join(' ');

    AProcess::ProcessCreationInfo info;
    info.executable = executable;
    info.args = AProcess::ArgStringList { std::move(arguments) };
    info.stdOutFile = output;
    info.stdErrFile = errors;
    auto process = AProcess::create(std::move(info));
    process->run();
    // not waitForExitCode(): it has no timeout, and the tool may wait for a device that never comes
    const auto deadline = std::chrono::steady_clock::now() + TOOL_TIMEOUT;
    while (!process->isFinished()) {
        if (std::chrono::steady_clock::now() > deadline) {
            process->kill();
            throw error("{} {} did not finish in {} s"_format(name, commandLine, TOOL_TIMEOUT.count()), hint);
        }
        std::this_thread::sleep_for(20ms);
    }
    const auto code = process->exitCodeNonBlocking().valueOr(-1);
    const auto text = AString::fromUtf8(AByteBuffer::fromStream(AFileInputStream(output))) +
                      AString::fromUtf8(AByteBuffer::fromStream(AFileInputStream(errors)));
    if (code != 0) {
        throw error("{} {} failed ({}): {}"_format(name, commandLine, code, trimmed(text)), hint);
    }
    return text;
}

/// Runs `adb [-s serial] <arguments>` and returns its stdout.
AString adb(const APath& executable, const AOptional<AString>& serial, std::initializer_list<AString> arguments) {
    AStringVector all;
    if (serial) {
        all << "-s" << *serial;
    }
    all.insertAll(AStringVector(arguments));
    return runTool(executable, std::move(all), "check `adb devices`; with several devices pass --serial");
}

/// The last `discovery {...}` line the agent wrote to logcat.
AJson lastDiscoveryFromLogcat(const AString& logcat) {
    AOptional<AString> json;
    for (const auto& line : logcat.split('\n')) {
        if (const auto at = line.find("discovery {"); at != AString::NPOS) {
            json = trimmed(line.substr(at + std::string_view("discovery ").size()));
        }
    }
    if (!json) {
        throw error("no remote agent has written its discovery to logcat",
                    "the application must link aui::dev_extras and call ARemoteDebug::start(); start it and retry");
    }
    return AJson::fromString(*json);
}

/// The address of the device in the local network.
AString deviceAddress(const APath& executable, const AOptional<AString>& serial) {
    const auto route = adb(executable, serial, { "shell", "ip", "route", "get", "1.1.1.1" });
    const auto at = route.find(" src ");
    if (at == AString::NPOS) {
        throw error("the device has no route to a network", "connect it to Wi-Fi, or attach without --lan");
    }
    const auto rest = route.substr(at + 5);
    return trimmed(rest.substr(0, rest.find(' ')));
}

AppInfo storeTarget(AppInfo app, const Directories& directories) {
    if (!isAgentReachable(app)) {
        throw error("{}:{} does not answer"_format(app.host, app.port),
                    app.host == "127.0.0.1"
                        ? "the application may have been restarted: run `attach` again; check the logcat of the device"
                        : "the application has to listen on the network (AUI_REMOTE_BIND=0.0.0.0, on Android `adb "
                          "shell setprop debug.aui.remote.bind 0.0.0.0` before the start) and the firewall "
                          "has to let the port in");
    }
    discovery::store(app, directories.discovery);
    return app;
}

AJson describe(const AppInfo& app) {
    return AJson {
        { "pid", int(app.pid) }, { "host", app.host }, { "port", int(app.port) }, { "exe", app.exe },
        { "hint", "now run `pair {0}` (the code is on the screen of the application), then use the commands with "
                  "--pid {0}"_format(app.pid) },
    };
}

/// The UDID of the only iOS device on usbmux, or the one given.
AString iosDevice(const ParsedArgs& args) {
    if (auto udid = args.get("udid")) {
        return *udid;
    }
    AStringVector devices;
    const bool network = args.has("lan");
    for (const auto& line : runTool(findIdeviceTool(args, "idevice_id"), { network ? "-n" : "-l" },
                                    "connect the device with a cable and trust this computer")
                                .split('\n')) {
        if (auto udid = trimmed(line); !udid.empty()) {
            devices << udid;
        }
    }
    if (devices.empty()) {
        throw error(network ? "no iOS device is found in the network" : "no iOS device is connected",
                    network ? "the device has to be paired over a cable once, with \"Show this iPhone when on Wi-Fi\" "
                              "in Finder, and be in the same network"
                            : "connect it with a cable, unlock it and trust this computer");
    }
    if (devices.size() > 1) {
        throw error("several iOS devices are connected: " + devices.join(", "), "pass --udid");
    }
    return devices.first();
}

/// Where the agent of an iOS application keeps its discovery files, relative to the data container of the app.
constexpr auto IOS_REMOTE_DIRECTORY = "Library/Application Support/.aui/remote";

/// Runs `afcclient -u <udid> --container <bundle> <command...>` and returns its output; afcclient exits with 0 on
/// errors too, so its output is checked.
AString afc(const APath& executable, const AString& udid, bool network, const AString& bundle, AStringVector command) {
    AStringVector all { "-u", udid, "--container", bundle };
    if (network) {
        all << "-n";
    }
    all.insertAll(command);
    const auto hint = AString("the application has to be a development build (get-task-allow) installed on the device");
    const auto text = runTool(executable, std::move(all), hint);
    for (const auto& line : text.split('\n')) {
        if (line.startsWith("ERROR") || line.startsWith("Error")) {
            if (line.contains("ApplicationLookupFailed")) {
                throw error("{} is not installed on {}"_format(bundle, udid), "check --bundle; " + hint);
            }
            if (line.contains("Not found")) {
                throw error("no remote agent has run in " + bundle,
                            "the application must link aui::dev_extras and call ARemoteDebug::start(); start it and retry");
            }
            throw error("afcclient: " + trimmed(line), hint);
        }
    }
    return text;
}

/// The discovery files in the container of the app, the newest start first. Files of processes that died without
/// removing them (iOS kills apps) are there too: the caller probes each.
AVector<AppInfo> iosDiscoveries(const APath& afcclient, const AString& udid, bool network, const AString& bundle) {
    const auto local = APath::getDefaultPath(APath::TEMP) / "aui-remote" / "ios" / udid;
    local.removeFileRecursive();
    local.makeDirs();
    AVector<AppInfo> result;
    for (const auto& line : afc(afcclient, udid, network, bundle, { "ls", IOS_REMOTE_DIRECTORY }).split('\n')) {
        const auto name = trimmed(line);
        if (!name.endsWith(".json")) {
            continue;
        }
        const auto file = local / name;
        afc(afcclient, udid, network, bundle, { "get", "{}/{}"_format(IOS_REMOTE_DIRECTORY, name), file });
        try {
            result << AppInfo::fromJson(AJson::fromString(AString::fromUtf8(AByteBuffer::fromStream(AFileInputStream(file)))));
        } catch (const AException&) {
            // a file being written, or not a discovery file
        }
    }
    if (result.empty()) {
        throw error("no remote agent has written its discovery file in " + bundle,
                    "the application must link aui::dev_extras and call ARemoteDebug::start(); start it and retry");
    }
    std::sort(result.begin(), result.end(), [](const AppInfo& a, const AppInfo& b) {
        return a.startedAt.toLong().valueOr(0) > b.startedAt.toLong().valueOr(0);
    });
    return result;
}

/// A free port of the loopback of this machine.
std::uint16_t freeLocalPort() {
    ATcpServerSocket socket(AInet4Address::fromArray({ 127, 0, 0, 1 }, 0));
    return socket.getAddress().port();
}

/// Starts `iproxy <local>:<device> -u <udid>` that outlives this process, waits until the agent answers through it.
/// @return the pid of iproxy and the local port, or nothing if the agent does not answer (iproxy is stopped then)
AOptional<std::pair<std::uint32_t, std::uint16_t>> forwardIos(const APath& iproxy, const AString& udid, const AppInfo& app) {
    const auto port = freeLocalPort();
    const auto log = APath::getDefaultPath(APath::TEMP) / "aui-remote" / "iproxy-{}.log"_format(port);
    AProcess::ProcessCreationInfo info;
    info.executable = iproxy;
    info.args = AProcess::ArgStringList { { "{}:{}"_format(port, app.port), "-u", udid } };
    info.stdOutFile = log;
    auto process = AProcess::create(std::move(info));
    process->run(ASubProcessExecutionFlags::DETACHED);
    const auto pid = static_cast<std::uint32_t>(process->getPid());

    AppInfo probe = app;
    probe.host = "127.0.0.1";
    probe.port = port;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (isAgentReachable(probe)) {
            return std::pair { pid, port };
        }
        std::this_thread::sleep_for(200ms);
    }
    discovery::terminateProcess(pid);
    return std::nullopt;
}

AJson attachIos(const ParsedArgs& args, const Directories& directories) {
    const auto bundle = args.get("bundle");
    if (!bundle) {
        throw ArgsError("usage: aui-remote cli attach --ios --bundle <bundle id> [--udid U] [--lan]");
    }
    const auto udid = iosDevice(args);
    const bool network = args.has("lan");
    const auto iproxy = network ? APath {} : findIdeviceTool(args, "iproxy");
    const auto afcclient = findIdeviceTool(args, "afcclient");
    for (auto app : iosDiscoveries(afcclient, udid, network, *bundle)) {
        if (!app.isSupported()) {
            continue;
        }
        if (network) {
            // the agent listens on the Wi-Fi of the device: connect to it directly. usbmuxd (`iproxy -n`) can't carry
            // it: it connects to the link-local IPv6 address, and the agent listens on IPv4
            for (const auto& address : app.addresses) {
                AppInfo direct = app;
                direct.host = address;
                if (isAgentReachable(direct)) {
                    direct.remote = true;
                    direct.exe = "{}@{}"_format(app.exe, udid);
                    discovery::store(direct, directories.discovery);
                    return describe(direct);
                }
            }
            continue;
        }
        if (auto forward = forwardIos(iproxy, udid, app)) {
            app.remote = true;
            app.host = "127.0.0.1";
            app.forwarderPid = forward->first;
            app.port = forward->second;
            // the key of a pairing is looked up by the executable: keep the pairings of devices apart
            app.exe = "{}@{}"_format(app.exe, udid);
            discovery::store(app, directories.discovery);
            return describe(app);
        }
    }
    throw error("the remote agent of {} does not answer"_format(*bundle),
                network ? "the application has to listen on the network: launch it with `xcrun devicectl device "
                          "process launch --environment-variables '{\"AUI_REMOTE_BIND\":\"0.0.0.0\"}' <bundle id>`; "
                          "it must be in the foreground"
                        : "start the application on the device (it must be in the foreground: iOS suspends apps in the "
                          "background) and retry");
}

}   // namespace

void stopForwarder(std::uint32_t pid, const Directories& directories) {
    for (const auto& app : discovery::list(directories.discovery)) {
        if (app.remote && app.pid == pid && app.forwarderPid != 0) {
            discovery::terminateProcess(app.forwarderPid);
        }
    }
}

bool isAgentReachable(const AppInfo& app) {
    try {
        (void) connectToAgent(app.host, app.port, app.certSha256, "/", 3s);
        return true;
    } catch (const AException&) {
        return false;
    }
}

AJson doAttach(const ParsedArgs& args, const Directories& directories) {
    if (args.has("ios")) {
        return attachIos(args, directories);
    }
    if (!args.has("adb")) {
        const auto host = args.get("host");
        const auto port = args.getInt("port");
        const auto cert = args.get("cert");
        if (!host || !port || !cert) {
            throw ArgsError("usage: aui-remote cli attach --adb [--serial S] [--lan] | attach --ios --bundle ID [--udid U] | "
                            "attach --host H --port P --cert SHA256 [--pid N] [--name NAME]");
        }
        const auto pid = args.getInt("pid").valueOr(*port);
        AppInfo app;
        app.pid = pid;
        app.port = *port;
        app.host = *host;
        app.remote = true;
        app.scheme = "wss";
        app.certSha256 = AString(cert->lowercase());
        app.exe = args.get("name").valueOr("app@{}"_format(*host));
        app.startedAt = "manual";
        return describe(storeTarget(std::move(app), directories));
    }

    const auto executable = findAdb(args);
    auto serial = args.get("serial");
    if (!serial) {
        serial = trimmed(adb(executable, std::nullopt, { "get-serialno" }));
    }
    const auto discoveryJson = lastDiscoveryFromLogcat(adb(executable, serial, { "logcat", "-d", "-s", "{}:I"_format(LOGCAT_TAG) }));
    auto app = AppInfo::fromJson(discoveryJson);
    app.remote = true;
    // the key of a pairing is looked up by the executable: apps on devices have the same one (`app_process64`)
    app.exe = "{}@{}"_format(app.exe, *serial);
    if (args.has("lan")) {
        app.host = deviceAddress(executable, serial);
    } else {
        const auto forwarded = trimmed(adb(executable, serial, { "forward", "tcp:0", "tcp:{}"_format(app.port) }));
        const auto local = forwarded.toUInt();
        if (!local) {
            throw error("unexpected answer of adb forward: " + forwarded, "run `adb forward --list`");
        }
        app.port = static_cast<std::uint16_t>(*local);
    }
    return describe(storeTarget(std::move(app), directories));
}

AJson doDetach(const ParsedArgs& args, const Directories& directories) {
    if (args.positional.empty() || !args.positional[0].toUInt()) {
        throw ArgsError("usage: aui-remote cli detach <pid>");
    }
    const auto pid = *args.positional[0].toUInt();
    stopForwarder(pid, directories);
    return AJson { { "detached", discovery::forget(pid, directories.discovery) }, { "pid", int(pid) } };
}

}   // namespace aui_remote::cli
