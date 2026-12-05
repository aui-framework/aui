#pragma once

#include "Args.h"
#include "Cli.h"

namespace aui_remote::cli {

/**
 * @brief Whether the agent of an attached application answers (a connection without a key is enough).
 */
bool isAgentReachable(const AppInfo& app);

/**
 * @brief `attach`: makes an application on another machine visible to the other commands.
 * @details
 * - `attach --adb [--serial S] [--lan]`: an Android device. The agent writes its discovery file on the device, where
 *   nobody can read it, so it also prints the same JSON to logcat; it is taken from there. Without `--lan` the port is
 *   `adb forward`ed to this machine; with `--lan` the client connects to the address of the device in the local network
 *   (the application has to listen there, `AUI_REMOTE_BIND` / `debug.aui.remote.bind`).
 * - `attach --ios --bundle ID [--udid U] [--lan]`: an iOS device on a cable. The discovery file is read from the data
 *   container of the app over AFC (`afcclient`, a development build), the port is brought here by `iproxy`, which keeps
 *   running in the background until `detach`. With `--lan` the device is reached over Wi-Fi (AFC included), at an
 *   address the agent published in the discovery file (it has to listen there, `AUI_REMOTE_BIND`).
 * - `attach --host H --port P --cert SHA256 [--pid N] [--name NAME]`: anything else that can be reached over the
 *   network, whose fingerprint is known.
 * @return the entry that was stored
 */
AJson doAttach(const ParsedArgs& args, const Directories& directories);

/**
 * @brief Stops the forwarder (`iproxy`) of the attached application with this pid, if it has one.
 */
void stopForwarder(std::uint32_t pid, const Directories& directories);

/**
 * @brief `detach <pid>`: forgets an attached application and stops its `iproxy`.
 */
AJson doDetach(const ParsedArgs& args, const Directories& directories);

}   // namespace aui_remote::cli
