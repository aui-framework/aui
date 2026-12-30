# Agentic development

An AI coding agent can run the whole loop on an AUI application: build, launch, look at the window, click and type, compare
the result and fix the code. This works through the remote agent of `aui::dev_extras`, an in-process JSON-RPC 2.0 server
on a WebSocket.

!!! warning

    The agent lets a client click, type and read what is on the screen. Link `aui::dev_extras` to development builds only
    and never ship it to users.

## Using aui-remote

This part is for those who work with an application someone else has prepared: a script or content developer, a tester,
a designer. It needs no C++, no CMake and no build of AUI. What you need is:

- **a development build of the application with the agent enabled.** The developers of the application do it once (see
  [Enabling](#enabling)); ask them for such a build. A usual release build has no agent, and `aui-remote` will find
  nothing in it;
- **`aui-remote` itself**, on your computer.

### Getting aui-remote

Download the archive for your computer from the assets of a [release of AUI](https://github.com/aui-framework/aui/releases)
and unpack it anywhere:

| Computer                  | Archive                          | Executable                                 |
|---------------------------|----------------------------------|--------------------------------------------|
| Linux x86_64              | `aui-remote-linux-x86_64.tar.gz` | `aui-remote`                               |
| macOS (Apple Silicon)     | `aui-remote-macos-arm64.tar.gz`  | `aui-remote.app/Contents/MacOS/aui-remote` |
| Windows x86_64            | `aui-remote-windows-x86_64.zip`  | `aui-remote.exe`                           |
| Windows on ARM            | `aui-remote-windows-arm64.zip`   | `aui-remote.exe`                           |

The archives are not signed. On macOS, run `xattr -dr com.apple.quarantine aui-remote.app` once after unpacking; on
Windows, SmartScreen may ask to confirm the first start. A release ships the `aui-remote` that speaks to applications
built with the same version of AUI; when something does not match, take the release your application uses.

For Android, install the [Android SDK platform tools](https://developer.android.com/tools/releases/platform-tools)
(`adb`) and enable USB debugging on the device.

### Two ways to use it

- **The window.** Start `aui-remote` without arguments. It lists the running applications; pick one, type the 6-digit
  code that the application shows (only the first time) and you see the window of the application, click and type into it, hover a view
  to see its bounds and click it to see its properties, like in the devtools.
- **The command line**, `aui-remote cli <command>`, for scripts and AI agents. `aui-remote cli help` lists the
  commands. Every command prints a JSON object, so a script can read the result.

Tick "Allow Claude to use AUI Remote" in the window and Claude Code learns to use the command line on its own: ask it
to open a screen, click through a scenario and show a screenshot.

### An application on the same computer

```bash
aui-remote cli list                  # running applications with the agent, and whether they are paired
aui-remote cli pair <pid>            # the application shows a 6-digit code in its window and its log
aui-remote cli pair <pid> --code 123456
aui-remote cli screenshot --pid <pid>
```

Pairing is needed once per application: the next starts are trusted. With `aui-remote cli launch -- <path to the
application>` no pairing is needed at all.

### An application on an Android device

Install the development build on the device, connect it with a cable and start the application, then:

```bash
aui-remote cli attach --adb          # finds the application in the log of the device and forwards its port
aui-remote cli pair <pid>            # the code is on the screen of the device
aui-remote cli pair <pid> --code 123456
aui-remote cli screenshot --pid <pid>
aui-remote cli click 200 300 --pid <pid>
aui-remote cli logs --pid <pid>
```

After `attach` the application is in the list of the window too. Run `attach` again every time the application is
restarted; the pairing is remembered. Without a cable, over Wi-Fi, see [Local network](#local-network).

### iOS

Not tried yet. The agent works on iOS as everywhere, but there is no `attach` for it: the port of an application on a
device has to be forwarded by hand (`iproxy` of libimobiledevice) and the discovery line read from the log of the
device (Console.app), then `aui-remote cli attach --host 127.0.0.1 --port <port> --cert <certSha256> --pid <pid>`. The application
has to listen on a fixed port then (`ARemoteDebug::Options::port`).

### When nothing is found

- `list` is empty: the application is a build without the agent, or it has not started yet. Ask whoever made the build
  whether the agent is enabled in it.
- `attach --adb` says the agent does not answer: start the application on the device and retry; `adb logcat -c` before
  the start helps when an old line of the log gets in the way.
- A command says `STALE_REF`: the screen has changed, find the view again (`find`, `interactive`).

### Scripts and application functions

The developers of the application can add [functions](#application-functions) of their own, for example one that runs
a piece of a script in the application, reloads a script or opens a particular screen. `aui-remote cli functions`
lists them, `aui-remote cli call <name> --args '{...}'` calls them. That's the way to reach the scripting layer of an
application, which the view tree knows nothing about.

## Enabling

Remote debugging is opt-in: linking `aui::dev_extras` does nothing by itself, the application has to start
[ARemoteDebug] from its code. Link the module to development builds only:

```cmake
auib_import(aui https://github.com/aui-framework/aui COMPONENTS core views dev_extras VERSION ${AUI_VERSION})
```

<!-- aui:snippet examples/ui/remote_debug/CMakeLists.txt aui_link_dev_extras -->

Then start the agent in `AUI_ENTRY`. `AUI_DEBUG` keeps it out of release builds and `__has_include` keeps the code
compiling when `aui::dev_extras` is not linked:

<!-- aui:snippet examples/ui/remote_debug/src/main.cpp ARemoteDebug_include -->
<!-- aui:snippet examples/ui/remote_debug/src/main.cpp ARemoteDebug_start -->

The condition is yours to write: a command line flag, a setting or a debug menu item work as well. The code is the same
on every platform, including Windows, Android and iOS, where there is no convenient way to set an environment
variable. The agent listens on `127.0.0.1` at a random port (set `Options::port` to pin it) and writes
`~/.aui/remote/<pid>.json` with the port and the fingerprint of its certificate. A client on another machine can't read
that file: see [Devices and the network](#devices-and-the-network).

The complete application is `examples/ui/remote_debug`.

## Devices and the network

A client finds an application of its own machine through the discovery file. An application on an Android device (or on
another computer) writes that file where the client can't read it, so the agent also prints the same JSON to the log
(on iOS the file itself is copied from the device, see [iOS over usbmux](#ios-over-usbmux)):

```
I ARemoteDebug: discovery {"protocol":1,"pid":12345,"port":41567,"scheme":"wss","certSha256":"3f...","exe":...}
```

`aui-remote cli attach` takes the JSON from there and stores it next to the local discovery files, after which `list`,
`pair` and every other command work with `--pid` of the application on the device. A screenshot of an attached
application travels in the answer (`inline`) and is saved on the host, so the printed `path` is readable there. On Android
the agent keeps its files (the discovery file, the trusted keys) in the data directory of the application, since there is
no home directory; on iOS in `Library/Application Support/.aui/remote` of the data container of the application.

### Android over adb

The agent listens on the loopback of the device, and `adb forward` brings that port to the host. Nothing is exposed to
the network:

```bash
adb install -r app-debug.apk && adb shell am start -n <package>/<activity>
aui-remote cli attach --adb [--serial <serial>]    # reads logcat, runs `adb forward tcp:0 tcp:<port>`, checks the agent answers
aui-remote cli pair <pid>                          # the 6-digit code is on the screen of the device
aui-remote cli pair <pid> --code 123456
aui-remote cli screenshot --pid <pid>
```

`adb` is taken from `--adb-path`, `$ADB`, `$ANDROID_HOME/platform-tools` or `PATH`. Things that go wrong:

- **The port changes on every start**, and so does the certificate. After the application restarts (or the device
  reconnects) run `attach` again; `list` drops entries that stopped answering. A fixed port (`AUI_REMOTE_PORT`, below)
  only saves the forward, the fingerprint is new anyway.
- **`attach` reads an old line of logcat** if the application died and the new one has not started the agent yet. It
  says that the agent does not answer; start the application and retry. `adb logcat -c` before the launch avoids it.
- **Several devices**: pass `--serial`. `adb` itself refuses to guess.
- **The pairing is remembered per device**: the client appends `@<serial>` to the executable name, because every
  Android app is `app_process64`.
- An Android application has no environment variables, so `Options::fromEnvironment` also reads system properties,
  `adb shell setprop debug.aui.remote.port 40000` (`debug.aui.remote.bind`). They have to be set before the start.

### iOS over usbmux

An iOS device on a cable is reached the same way as Android over adb, with [libimobiledevice](https://libimobiledevice.org)
in place of adb (`brew install libimobiledevice`; on Linux `libimobiledevice-utils` and `libusbmuxd-tools`). The
application has to be a development build (signed with `get-task-allow`, as Xcode installs it), started on the device and
kept in the foreground:

```bash
aui-remote cli attach --ios --bundle <bundle id> [--udid <udid>]   # reads the discovery file over AFC, starts `iproxy`
aui-remote cli pair <pid>                                          # the 6-digit code is on the screen of the device
aui-remote cli pair <pid> --code 123456
aui-remote cli screenshot --pid <pid>
aui-remote cli detach <pid>                                        # stops `iproxy`
```

- **The discovery file instead of the log.** The log of an iOS application is not where a tool on the host can read it,
  so `attach` copies the discovery files from `Library/Application Support/.aui/remote` of the data container of the
  application (`afcclient --container <bundle id>`; that is why a development build is needed). iOS kills applications
  without letting them remove the file, so stale files of dead processes stay there: `attach` tries them from the newest
  start and takes the first agent that answers.
- **`iproxy` keeps running.** It carries the port of the agent (the loopback of the device) to a free port of the
  loopback of the host, and outlives `attach`. Its pid is stored with the attached application: `detach` stops it, and
  so does `list` when it drops an entry that stopped answering.
- **A suspended application does not answer.** iOS suspends an application that goes to the background (the screen is
  locked, another application is opened), its agent included. Keep it in the foreground while you work with it.
- **Several devices**: pass `--udid` (`idevice_id -l` lists them). The pairing is remembered per device (`@<udid>`
  after the executable name). `--idevice_id-path`, `--afcclient-path` and `--iproxy-path` point to the tools if they
  are not in `PATH`.
- **Over Wi-Fi**: `attach --ios --lan` reads the discovery file over the network (`afcclient -n`; the device has to be
  paired over a cable once and shown "when on Wi-Fi" in Finder) and connects to the address of the device directly, no
  `iproxy`. The application has to listen there: launch it with `AUI_REMOTE_BIND=0.0.0.0` (below). An agent that
  listens beyond the loopback writes its IPv4 addresses to the discovery file (`addresses`), `attach` takes the first one
  that answers. `iproxy -n` is no way around it: usbmuxd connects to the link-local IPv6 address of the device, where the
  agent does not listen.
- An iOS application gets no environment from the home screen. To pass `AUI_REMOTE_PORT` or `AUI_REMOTE_PAIRING`,
  launch it with them: `xcrun devicectl device process launch --device <udid> --environment-variables
  '{"AUI_REMOTE_PAIRING":"session"}' <bundle id>`, or set them in the scheme of the Xcode project.

### Local network

When the device can't be on a cable, or the application runs on another computer, let the agent listen on the network:

| What | Environment (desktop) | Android property |
|---|---|---|
| Address to listen | `AUI_REMOTE_BIND=0.0.0.0` | `adb shell setprop debug.aui.remote.bind 0.0.0.0` |
| Port | `AUI_REMOTE_PORT=40000` | `adb shell setprop debug.aui.remote.port 40000` |

On iOS the variables are passed at the launch: `xcrun devicectl device process launch --device <udid>
--environment-variables '{"AUI_REMOTE_BIND":"0.0.0.0"}' <bundle id>`.

or `ARemoteDebug::Options::bindAddress` and `port` in code. Then:

```bash
aui-remote cli attach --adb --lan                    # the address of the device comes from `adb shell ip route`
aui-remote cli attach --ios --lan --bundle <id>      # the address comes from the discovery file, read over Wi-Fi
aui-remote cli attach --host 192.168.1.50 --port 40000 --cert <certSha256 from the log> --pid 1
```

The traffic is `wss://` pinned to the fingerprint and a client has to be paired, so a stranger in the same network can
neither read nor drive the application, but it still can try the 6-digit code (a few attempts are allowed) and see that
the application exists: use it in your own network only. The agent logs a warning when it listens beyond the loopback.
A firewall has to let the port in; guest Wi-Fi networks often isolate clients from each other, in which case only
`adb forward` works. `aui-remote cli detach <pid>` forgets an attached application.

## Encryption

The agent speaks `wss://` only; there is no plain `ws://` mode. It generates a self-signed certificate on every start
and publishes its SHA-256 fingerprint as `certSha256` in the discovery file. A client must accept the server only when
the certificate matches that fingerprint: the discovery file (readable by its owner only) is the trusted channel, so
the traffic, including the key and the screenshots' paths, can't be read or altered by whoever sniffs the network.
[AWebsocket] does it with `Options::expectedFingerprint`.

[AWebsocketServer] with `Config::tls` and [ATlsSession] from `aui::crypt` are the building blocks.

## Pairing

A client that connects for the first time has to be paired, so that nothing on the machine can drive the application
behind your back:

1. The client calls `pair.begin`. The application writes a 6-digit code to the log and shows it in an overlay over its
   window.
2. A human types the code into the client (the GUI of `aui-remote`, or tells it to the agent that uses its CLI).
3. The client calls `pair.confirm` with `{ code, key }`, where `key` is a random string the client has just generated.

Pairing is a one-time procedure. The application stores a SHA-256 of the key (not the key itself) next to the path of its
executable, and the client stores the key the same way, so from now on the client connects with
`wss://127.0.0.1:<port>/?key=<key>` and needs no code, even after the application is restarted.
A code is valid for 2 minutes and 3 attempts (a refused `pair.confirm` reports `data.attemptsLeft`); after a few wasted codes `pair.begin` is refused (`RATE_LIMITED`, -32007)
for a period that doubles every time. Until paired, a connection can call nothing but `pair.begin` and
`pair.confirm`; connections with an `Origin` header (web pages) are rejected altogether.

To check every scenario while debugging, set `Options::pairing` (or the environment variable `AUI_REMOTE_PAIRING`,
read by `ARemoteDebug::Options::fromEnvironment()`):

| Value      | Behavior                                                                          |
|------------|-----------------------------------------------------------------------------------|
| `remember` | the default; the client is paired once                                            |
| `session`  | the client is trusted until the application exits; after a restart the code is asked again |
| `always`   | the code is asked on every connection, even from a client with a known key; `aui-remote cli` opens a connection per command, so only its GUI can work with it |

Where the hashes are kept is `Options::trustedKeysFile`: by default `~/.aui/remote/trusted` on desktop and the
application data folder on Android, `Library/Application Support/.aui/remote/trusted` of the container on iOS. On Emscripten nothing survives a reload, so it behaves like `session`.

When the client launches the application itself, it passes a key in the environment variable `AUI_REMOTE_KEY`, and no
pairing is needed. `ARemoteDebug::Options::fromEnvironment()` reads it, as in the example above.

### Message boxes

A native message box (`AMessageBox::show`) runs its own event loop until somebody answers it. Meanwhile the UI thread
does nothing else, so every command that needs it (screenshots, input, functions) times out, and no command can press
the button. An application started with `launch` has nobody in front of it, so `Options::fromEnvironment()` sets
`Options::messageBoxes` to `MessageBoxPolicy::ANSWER` when `AUI_REMOTE_KEY` is set: the message box is not shown, it
is answered at once and logged as a warning. The answer is the one that changes the least (OK, Cancel, or No for a
yes/no question) unless the client has queued another one. `AUI_REMOTE_MESSAGE_BOXES=native|answer` overrides the
policy, i.e., to answer message boxes of an application started some other way.

```bash
aui-remote cli message-boxes                 # what was answered: title, message, buttons, answer
aui-remote cli message-box-answer yes        # the next message box offering Yes gets it
```

Both work on the network thread of the agent, so they answer even when the UI thread is busy. The hook is
`AMessageBox::setHandler`, which tests can use as well.

### Keys of aui-remote

Keys live in `~/.aui/remote/clients` (mode 0600). There are two kinds:

- the session key, `<pid>-<startedAt>.session`: valid until the application process exits. `launch` generates one and
  passes it in `AUI_REMOTE_KEY` (picked up by `Options::fromEnvironment()`), so launched applications need no pairing;
- the paired key, `<exe name>-<hash of exe path>.key`: valid across restarts of the same executable.

For any other application, `pair <pid>` asks it to show a 6-digit code (in its window and log) and `pair <pid> --code`
confirms it with a new random key. What is kept depends on the pairing policy of the application
(`ARemoteDebug::Options::pairing`, or `AUI_REMOTE_PAIRING`):

| Policy               | The application                       | The client keeps |
|----------------------|---------------------------------------|------------------|
| `remember` (default) | trusts the client after restarts      | the paired key   |
| `session`            | trusts the client until it exits      | a session key    |
| `always`             | asks for the code on every connection | nothing          |

Every CLI command is a connection of its own, so `always` is usable from the GUI only. The paired key survives a run of
the application with `session` or `always`: it is deleted only when an application with `remember` rejects it.

`pair` on an application that already accepts the stored key answers `alreadyPaired` without asking for a code. When an
application rejects a stored key (it forgot the client), the key is deleted and the error says to pair again.

Applications are discovered through `~/.aui/remote/<pid>.json`. `list` deletes the discovery files and the session keys
of dead processes; paired keys are kept.

## Protocol

Text frames, JSON-RPC 2.0, protocol version 1. Errors carry `data.hint` with a suggestion for the next step.

| Method                                                | Purpose                                                        |
|-------------------------------------------------------|----------------------------------------------------------------|
| `session.hello`                                       | protocol version, pid and the list of methods                  |
| `window.list`                                         | windows and their ids                                          |
| `window.resize`                                       | resizes a window (`width`, `height`), answers when the layout is done |
| `window.setScale`                                     | the DPI scale on top of the system one (`factor` or `reset`)   |
| `animation.clock`                                     | controls animated properties (`paused`, `stepMs`, `scale`)      |
| `window.vsync`                                        | reads or sets vertical sync (`interval` or `enabled`)          |
| `view.tree`, `view.find`, `view.properties`           | inspect views; `view.find` filters by `type`, `text`, `assName`|
| `view.hitTest`, `view.interactive`                    | the views under a point; controls, text fields and views with a `clicked` connection |
| `view.scrollIntoView`                                 | scrolls the scroll areas around a view so that it is visible   |
| `screenshot`                                          | saves a PNG to the temp folder and returns its path; `ref` crops to a view, `crop` to an area, `scale` downscales, `annotate` numbers the interactive views; `inline: true` returns the PNG as base64 in `data` instead of a `path` |
| `input.pointer`                                       | `click`, `doubleClick`, `press`, `release`, `move`, `drag`, `scroll`, `longPress`, `fling` |
| `input.touch`                                         | several fingers at once: `pinch`, `rotate` or arbitrary tracks |
| `input.gesture`                                       | a long press gesture alone, for clients that hold the finger themselves |
| `input.type`, `input.key`                             | typed text and key presses with modifiers; they go to the window of `ref`, or `windowId` |
| `wait.idle`, `wait.view`                              | wait until nothing is happening / until a view appears or is gone |
| `frames.subscribe`, `frames.unsubscribe`, `frames.ack` | a stream of window frames with the view tree, see below     |
| `diag.log`                                            | recent log entries                                             |
| `fn.list`, `fn.call`                                  | application functions, see below                               |

`input.pointer` with `move` only moves the mouse, which is how to get a hover state without a click. The `pointer` param
selects the device: `mouse` or `finger`, which delivers the same actions as touch events of finger 0 (`button` is
ignored then). Without it, the pointer is the one native to the platform: `finger` on Android and iOS, `mouse` elsewhere;
`session.hello` and the discovery file report it as `defaultPointer`.

`click` holds the button for 50 ms before releasing it, and the call returns only after the release was delivered.

`wait.idle` needs a moment with no scheduled frame, no pending layout and an empty message queue of the UI thread. An
application that renders all the time never has one, so the call ends with `TIMEOUT` (-32005); wait for a line in the
log or use `wait.view` instead.

Touch gestures always use fingers, whatever `pointer` says, and the call returns once the last finger is lifted:

- `longPress` holds finger 0 for `durationMs` (600 by default), then delivers the long press gesture and lifts the
  finger. AUI has no long press timer of its own: on Android the gesture comes from the system, so the agent sends it
  the same way. The result has `handled`; a handled long press is not followed by a click.
- `fling` moves finger 0 by `dx`, `dy` with `velocity` px/s (2000 by default), a move per 16 ms, and lifts it, so the
  kinetic scroll of [the scroll area](aui_scrollarea.md) continues on its own; `wait.idle` waits for it to stop. AUI takes the velocity from
  the distance between the last moves, so a way shorter than three steps (`3 * velocity / 60`) gives a slower fling;
  the result reports the `velocity` delivered.
- `input.touch` plays `fingers: [{ finger, points: [{ x, y, t }] }]` (`t` in ms from the start, up to 30 s; between the
  points a finger moves smoothly), or a `gesture` around `ref` or `x`, `y`: `pinch` (`from`, `to`: the distance
  between two fingers, `angle` of the line between them) or `rotate` (`degrees`, `distance` between the fingers), both
  over `durationMs` (300 by default). AUI handles two-finger gestures in [A2FingerTransformArea] (pan, scale, rotation);
  other views see the fingers as separate pointers.
- `input.gesture` with `gesture: "longPress"` delivers only the gesture at the point. The `aui-remote` GUI sends it
  when a finger has been held still for 500 ms in T mode.

`screenshot` takes `crop: { x, y, width, height }` in logical pixels of the window (cut by the window, can't be combined
with `ref`) and `scale` in (0, 1], which downscales the result after cropping. `scale` of the result is pixels of the
saved image per logical pixel, with the downscale included, so dividing a point of the picture by it (and adding the
origin of `crop`) always gives window coordinates.

`screenshot` with `annotate: true` draws a numbered box over every interactive view that can be seen (set-of-mark) and
returns `marks: [{label, ref, role, text, rect}]`, so the numbers on the picture lead straight to refs for
`input.pointer`. The views are those of `view.interactive`, minus the ones inside an already marked view (the label of a
button); `rect` is in logical pixels of the window. The refs are of a new generation, like after `view.interactive`. The
marks are drawn into the saved image only: the window and the frame stream don't show them.

`window.resize` returns once the size has stayed the same for 100 ms with no pending layout, so a screenshot taken right
after it shows the new size. A window is never smaller than its contents need nor larger than 16384 pixels per axis, and
the window manager may adjust the size too; in that case the result also has `requestedWidth`, `requestedHeight`,
`minWidth`, `minHeight`, `maxWidth` and `maxHeight`.

`window.setScale` does what the Scale slider of the in-process devtools does: it multiplies the DPI ratio of the window
by `factor` (0.25..4, `ASurface::setScalingParams`), so the contents are laid out as on a screen with a different pixel
density while the window keeps its size in pixels, unless the contents no longer fit: then the window grows to their
minimum size and stays like that after the scale goes back. `reset: true` returns to the system scale. It answers when the layout
has settled, with `scalingFactor` and the resulting `dpi`. `window.list` and every `frames.frame` report
`scalingFactor` too.

`animation.clock` controls the UI thread's shared clock for [animated properties](ui-animations.md).
With no parameters it returns `{ paused, scale, active }`. Use `paused` to stop or resume playback and `scale`
to change its speed (0.01 to 100). A nonnegative integer `stepMs` pauses and advances the clock by that
many milliseconds. `wait.idle` waits for running transitions and ignores paused ones.

```sh
aui-remote cli animations pause
aui-remote cli click 200 80
aui-remote cli animations step 100
aui-remote cli wait-idle
aui-remote cli screenshot
aui-remote cli animations resume
```

`window.vsync` without params answers `{ supported, interval }`: the swap interval of the window's rendering context,
0 when vsync is off. `interval` (0, 1, 2...) or `enabled` sets it through `IRenderingContext::setSwapInterval`; the
context applies it when it paints the next frame, and the method answers once `swapInterval()` reports the new value.
A context without swap control (`isVsyncSupported()` is false) answers `supported: false`, and setting it is an
error. Measuring frame rates is the usual reason: with vsync on, the rate never goes above the refresh rate of the
display.

For three seconds after every command, each window shows a pink "this AUI application is being debugged/controlled
remotely" banner at its top edge. Hover and click also leave a pink pointer on the screen for the same time (an arrow
for the mouse, a circle for a finger, plus a ripple on click), so someone sitting in front of the application can see
what the agent is doing. Between `press` and `release` both stay on the screen. Both are drawn by `aui.dev_extras` at the end of the
frame ([AWindow::postRender]) and never appear in screenshots: `screenshot` renders a clean frame first.

Views are addressed by refs (`v<generation>:<id>`). A ref stops working when the view dies or the tree was re-listed;
the agent answers `STALE_REF` (-32002) and the client should repeat `view.find`.

## Frame stream

An interactive client (i.e., a remote debugger window) doesn't poll `screenshot`. It sends `frames.subscribe` with
`{ windowId?, scale?, quality? }` (`scale` in (0, 1], default 0.5; JPEG `quality` 1..100, default 70) and then the
application pushes a `frames.frame` notification (a JSON-RPC message without `id`) every time the window has finished
rendering a frame. The first one comes right after subscribing. `frames.unsubscribe` stops the stream, so does closing
the connection. Subscribing again on the same connection replaces the parameters and restarts with a full tree.

```json
{ "jsonrpc": "2.0", "method": "frames.frame", "params": {
    "seq": 7, "width": 400, "height": 300, "windowWidth": 800, "windowHeight": 600,
    "jpeg": "<base64>",
    "tree": { "base": 5, "root": "v1:1", "upsert": { "v1:9": { "type": "ALabel", "text": "Hi", "x": 0, "y": 0,
                                                              "w": 40, "h": 20, "absX": 10, "absY": 10,
                                                              "visible": true, "children": [] } },
              "remove": ["v1:12"] } } }
```

`width` and `height` are the size of the encoded image in pixels, `windowWidth` and `windowHeight` are the logical size
of the window. The tree is a flat map of refs to nodes (`type`, `text` and `name` (ASS names) if there are any, `layout` of
a container, geometry relative to the parent and to the window, `padding` and `margin` as `[left, top, right, bottom]`
unless they are zero, `visible`, `children` as refs), the same refs as in `view.tree`.

The tree is not sent in full every time: it is a difference against the last tree the client has confirmed with
`frames.ack` (params `{ seq }`), `base` being the `seq` of that frame, or `null` for a full tree. `upsert` holds every
node that is new or differs from the base (the whole node replaces the old one), `remove` holds refs of vanished nodes.
A client applies the diff to the tree of frame `base` and then acknowledges the frame. Since frames can be dropped, a
diff never depends on frames that were not acknowledged.

There is at most one frame in flight per connection. While one is being sent, newer renders are not queued; when the
send completes, a frame with the current state is sent. The remote control overlay is not in the frames.

!!! note

    `frames.ack` does not show the overlay banner, unlike other commands: otherwise acknowledging a frame would
    render the next one, forever.

## Application functions

Application specific functions help to reach states that are tedious to click through:

```cpp
ARemoteDebug::start()->registerFunction("openDocument", "arguments: { path: string }", [](const AJson& args) {
    openDocument(args["path"].asString());
    return AFuture<AJson>::fromValue(AJson { { "ok", true } });
});
```

They also answer what the view tree can't. An OpenGL canvas, a game or a video is a single view whatever it shows, so
a function that reports the state under a point or switches a feature at runtime replaces guessing from screenshots. A
function can force the order of asynchronous work too, which turns a bug that comes and goes into a reproduction.
`fn.list` lists the functions and `fn.call` runs them; in `aui-remote cli` these are `functions` and `call`.

## Using with an agent

`aui-remote` (module `aui.remote`) wraps the protocol into a command line that an agent can call; its GUI installs a
skill that teaches the agent the loop. It is built for the host along with AUI and comes in `bin/` of AUI
distributions, next to `aui.toolbox`. In a consumer project, find it through the `aui` entry of
`build/package-lock.json`, which AUI.Boot writes on configure:

- `as_subdirectory` is `false`: the tool is `<install_dir>/bin/aui-remote`;
- `as_subdirectory` is `true` (`-DAUIB_AUI_AS=ON`, see [configure flags](aui-configure-flags.md)): AUI is a part of the
  consumer's build, so build it with `cmake --build build -t aui.remote` and take `build/bin/aui-remote`.

The `source_dir` of the same entry (`~/.aui/repo/aui-<hash>`) is where the sources of that AUI are: read them, and with
`as_subdirectory` edit them, to see what the agent and the client do. Android and iOS builds are cross-compiled and
don't build `aui-remote`: use the one of a host build.

Anything that speaks WebSocket works as well.

The commands are listed by `aui-remote cli help`; the skill contains the same table and the instructions for the agent.

## Running in a headless environment

aui-remote itself does not set up environments: it only talks to AUI applications. How an application behaves on a
particular desktop is a matter of AUI. A headless environment is optional: an agent prefers one if it can get one, so
the windows don't get in the user's way, and otherwise works on the desktop. An example that worked on Linux with GNOME
(mutter 50) and the X11 backend of AUI:

```bash
# if dbus-daemon is available, give the compositor a session bus of its own, so it doesn't touch services and portals
# of the user's session:
#   export DBUS_SESSION_BUS_ADDRESS=$(dbus-daemon --session --fork --print-address=1)
mutter --headless --wayland --virtual-monitor 1920x1080 --wayland-display aui-agent > mutter.log 2>&1 &
MUTTER_PID=$!
# the log says "Using public X11 display :N"; Xwayland's cookie is the newest of these files
XAUTH=$(ls -t /run/user/$(id -u)/.mutter-Xwaylandauth.* | head -1)

# X11 backend (the default one of AUI)
env -u WAYLAND_DISPLAY DISPLAY=:N XAUTHORITY=$XAUTH aui-remote cli launch -- ./app
# GTK backend (not tried yet)
env WAYLAND_DISPLAY=aui-agent AUI_PA=adw1 aui-remote cli launch -- ./app

kill $MUTTER_PID   # by pid: the user's desktop is mutter too, never kill by name
```

- The input of `click`, `type` and the rest is injected into the application by the agent, so it works there as
  anywhere else. The window manager is real: modality, focus and size hints behave as on the user's desktop.
- `echo "Xft.dpi: 144" | xrdb -merge` (with `DISPLAY` and `XAUTHORITY` of that display) gives the X11 backend a scale of
  1.5, to check how the app looks on a HiDPI screen.
- To debug how AUI itself interacts with the desktop (pointer grabs, size hints, modality), the input has to go through
  the OS instead: XTest on that display, i.e. a small Xlib program with `XTestFakeMotionEvent`,
  `XTestFakeButtonEvent`, `XTestFakeKeyEvent`, and `XGetImage` for screenshots of the actual window. There it stays
  inside the virtual monitor. Windows are placed at the center and overlap each other: check what is under the point
  (`XQueryPointer`) and activate the window (`_NET_ACTIVE_WINDOW`) before clicking.
- XTest does not reach Wayland windows (the GTK backend). In a GNOME session (the user's one, with their permission),
  OS-level input and screenshots of a monitor go through the D-Bus API of mutter:
  `org.gnome.Mutter.RemoteDesktop.CreateSession`, then `org.gnome.Mutter.ScreenCast.CreateSession` with
  `remote-desktop-session-id` and `RecordMonitor`, `Start`; `NotifyPointerMotionAbsolute` (monitor pixels),
  `NotifyPointerButton` (`BTN_LEFT` = 0x110), `NotifyKeyboardKeysym`; the stream is captured with
  `gst-launch-1.0 pipewiresrc path=<node of PipeWireStreamAdded>`. The session closes with the D-Bus connection that
  created it, so all the calls have to come from one process (Python with `gi`, not separate `gdbus` calls).
- With no headless environment at hand (macOS, Windows, other desktops), work in the user's environment. The input of
  `aui-remote` goes to the application, so it does not take over the user's pointer or keyboard.

## Debugging aui-remote with aui-remote

In a Debug build of AUI itself (`AUI_REMOTE_SELF_DEBUG`, on by default there; never in builds that AUI.Boot makes for a
consumer, nor in release packages) the GUI links `aui::dev_extras` and starts the remote agent, so the CLI can drive it
like any other app:

```bash
./build/bin/aui-remote cli launch -- $PWD/build/bin/aui-remote   # prints the pid of the GUI
./build/bin/aui-remote cli screenshot --pid <pid>
```

On macOS the executable is `build/bin/aui-remote.app/Contents/MacOS/aui-remote`.

Only the GUI starts the agent, CLI invocations don't, and the GUI does not list itself among the connections. The GUI
shows the frames of the app it inspects inside its own window, so a screenshot of the GUI shows both; compare it with a
screenshot of the inspected app taken directly.
