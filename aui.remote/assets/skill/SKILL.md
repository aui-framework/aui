---
name: aui-remote
description: Run, look at, click and type into a running AUI application (screenshot, view tree, input, logs) through its remote agent. Load it before changing anything visible in an AUI app and whenever the user asks to run, test or verify one, so the result is checked in the real window.
---

# Driving an AUI application

A UI change is not done until you have seen it work in the running application.

`{{EXE}} cli <command>` talks to the remote agent of an AUI application (module `aui::dev_extras`). Every command
prints one JSON object on the last line of stdout; on failure the exit code is non-zero and the object is
`{"error":{"code","message","data":{"hint"}}}`. Read `data.hint`.

The application must link `aui::dev_extras` (development builds only, never ship it) and call `ARemoteDebug::start()`
under `#if AUI_DEBUG` (see `examples/ui/remote_debug` in AUI). If it does not, ask the user before you add that: say that
it lets you control the application over a loopback port and that release builds don't get it. If the user declines,
don't add it, and say that the UI was not verified. The connection is `wss` to 127.0.0.1 with the certificate pinned from
the app's discovery file; `list` shows `supported: false` for apps that don't offer it.

## Start the application

```
{{EXE}} cli launch [--cwd dir] [--env K=V]... -- <exe> [args]
```

Prints `{pid, port, stdout, stderr}`. The app gets a trusted key in `AUI_REMOTE_KEY` (the app has to read it with
`ARemoteDebug::Options::fromEnvironment()`), no pairing needed. Stop it with `{{EXE}} cli stop <pid>`.

An application that was started by someone else (`./myapp`) must be paired once:

```
{{EXE}} cli list                      # running apps and whether they are paired
{{EXE}} cli pair <pid>                # the app shows a 6-digit code in its window
{{EXE}} cli pair <pid> --code 123456  # ask the user for the code
```

Never guess the code; after 3 wrong attempts it is void.

With several apps running pass `--pid N` to every command.

An application on an Android or iOS device is attached first (the app has to be running and call `ARemoteDebug::start()`):

```
{{EXE}} cli attach --adb [--serial S]         # Android: takes the agent from logcat and runs `adb forward`; --lan uses the Wi-Fi address
{{EXE}} cli attach --ios --bundle ID [--udid U]   # iOS (development build, in the foreground): reads the discovery file over AFC, starts `iproxy`; --lan: over Wi-Fi
{{EXE}} cli pair <pid> ...                    # as above, the code is on the device screen
```

After the app restarts, attach again: the port and the certificate are new. `attach --host H --port P --cert SHA256`
does the same for any machine whose agent listens on the network (`AUI_REMOTE_BIND=0.0.0.0`). `detach <pid>` forgets it (and stops its `iproxy`).

## The loop

1. On a screen you haven't seen yet, `screenshot --annotate`: the PNG has a numbered box over every clickable or
   typeable view, and `marks` maps each number to its ref. `interactive` lists the same without the picture;
   `find --type Button --text OK` searches.
2. Act: `click <ref>`, `click <x> <y>`, `type "text" [--ref R]`, `key Enter [--mod ctrl]`.
3. `wait-idle` after every input, then `screenshot` and look at the PNG whose path is in the result.
4. Fix the code, rebuild, `stop` and `launch` again.

Exercise the change the way a user would, and look at the PNG before and after: a counter is verified when its text
changes after clicking, not when the button exists. In your report, say what you clicked and what the screenshot showed.

## Commands

`{{EXE}} cli help` prints the same.

{{COMMANDS}}

Coordinates are logical pixels of the window (the screenshot may be scaled, see `scale` in its result).

## Rules

- Refs (`v<gen>:<id>`) go stale when the tree changes; on `STALE_REF` run `find` again.
- Always `wait-idle` after input before taking a screenshot, unless the content never goes idle, see
  [below](#applications-that-draw-their-own-content).
- Check `logs` when something does not work.
- Look at the screenshot, do not assume that the UI looks as intended.

## Where to run the application

Prefer a headless environment if you can get one, so that (a) the application's windows don't pop up over the user's
work and (b) the user's mouse and keyboard don't interfere with you. It is a preference, not a requirement: not every
platform and desktop has one. Without one, or when the user asked to debug an application that is already open, work in
the user's environment and say so in your report.

Never inject OS-level input (XTest and alike) into the user's session without permission: it moves their cursor, types
into whatever window has focus and may make the desktop ask to allow remote control. The input of this tool is
injected into the application and does none of that.

Examples of headless environments are in `docs/agentic-development.md` of AUI.

Run the application with the arguments and the configuration the user runs it with. If they say "it works here" and it
does not work for you, compare those first. An application may keep state between runs, such as a signed-in account,
settings or a server to connect to: it is the user's real data. Ask before you delete it or before an action you can't
take back, and check which environment the application connected to before you go on.

## Applications that draw their own content

An OpenGL canvas, a game or a video is one view in `tree`, `find` and `--annotate`, whatever it shows. It may also
produce frames all the time, and then `wait-idle` always ends with a timeout. For such content:

- Find what you are clicking by coordinates. Set a fixed window size with `resize` first and keep the coordinates in
  one place; they are only valid for that size.
- Wait for a line in the log, not for a pause. `launch` prints the paths of `stdout` and `stderr`.
- Look at the screen before you click a fixed point. A popup that opens only sometimes turns a blind click into a click
  on whatever is under it.
- An application started with `launch` never shows a native message box: it answers it at once (OK, Cancel or No) and
  logs it. `message-boxes` shows what was answered; `message-box-answer yes` before the action picks another answer.
  When commands time out in an application started otherwise, a message box may be waiting for a person.
- Ask the application instead of guessing from pixels. `ARemoteDebug::start()->registerFunction` exposes a function of
  your own under `#if AUI_DEBUG`, `functions` lists them and `call` runs them. A function that reports the state under a
  point or switches a feature at runtime answers in one call what screenshots do not answer at all.

## Spending less

- Learn the state from the log. Take a screenshot only for what is visible to the eye alone.
- `screenshot --ref R` crops to a view, `--crop x,y,w,h` to an area of the window, and `--scale 0.25` is enough to see
  which screen is open. Use the full size for small details only.
- `logs` returns JSON with every line. For a long session, filter the `stdout` file with `grep` instead.
- When the same steps are needed more than twice, such as getting past a sign-in or a loading screen, put them into a
  script that ends with the result. One call is cheaper than a screenshot after each click, and a script does not forget
  a step.

## Bugs that come and go

Rendering and loading depend on the order of asynchronous work, so a single run proves nothing.

- Do not write "fixed", "one-off" or "unrelated" until you have repeated the run. Compare how often the bug shows up in
  the same conditions before and after the change, and keep the counts: build, arguments, result.
- Prefer a loop that checks the result by itself. Run the check on known good and bad images first: `compare` gives the
  percentage of different pixels. If the check fails, the loop must stop, not continue without an answer.
- A bug that depends on order can often be forced: expose the order through `registerFunction` and shuffle it within one
  run. That is faster than restarting and gives a reproduction instead of a chance of one.
- Add diagnostics before you guess further. Log the state at the moment of failure, and for OpenGL read `glGetError`
  right after the call you suspect: when one thing renders wrong, the cause may be an earlier call that changed the state.
- If the user reports that a small change made the bug go away, take it as data about the cause, not as a fix.
- Before you stop an application with a reproduced bug, take a full screenshot and decide whether you still need it alive.
- The window gets no frames while the display is off, so the application looks hung and `screenshot` fails. Check that
  first. On macOS, `caffeinate -d -w <pid>` keeps the display on while the application runs. It can't wake a display that
  is already off: ask the user.

## Notes

### Starting

- Start the application with `{{EXE}} cli launch`, not by setting `AUI_REMOTE_KEY` yourself: `launch` stores the key it passes,
  a key you invent is unknown to the client and every command fails with "no longer trusts this client".
- The user often has their own instance of the same app running. Run `cli list` first and pass `--pid` (taken from the
  output of `launch`) to every command. Write it out in each command instead of keeping `--pid N` in one shell variable:
  zsh does not split variables, so `$R cli windows $P` sends `--pid 123` as a single argument.
- `stop` what you launched when you are done; leftovers pile up in `list`.
- If the app exits right away, `launch` returns `stderrTail`; read it before rebuilding anything.

### Looking

- On a screen you haven't seen yet, take `screenshot --annotate`: every interactive view gets a numbered box on the
  picture, and `marks` maps the numbers to refs, so "click 7" is `click <ref of mark 7>` without matching coordinates.
- Start with `tree` (compact text) and `interactive`; use `tree --json` or `props <ref>` only when you need geometry or
  inspector fields. `hit <x> <y>` tells what is under a pixel you saw on a screenshot.
- A dialog is a window of its own: `type` and `key` go to the window of `--ref`, or `--window`, or the main one.
- Numbers don't prove that the UI is right; look at the picture. `resize` once reported the right size while the
  contents were still laid out for the old one, and only the screenshot showed it.
- `screenshot` returns `scale`: screenshot pixels divided by it are the window coordinates that `click` and `hit` take.
  `--scale` is included in it; on a cropped screenshot add the origin of `crop`.
- Refs go stale after every `tree`/`find`/`interactive` call and after the UI changes. Re-run `find` on `STALE_REF`,
  don't reuse refs from an earlier step.
- An element of a long list may be outside of the visible part of its scroll area: `scroll-into-view <ref>` before
  clicking it or looking at it.

### Acting

- `wait-idle` after every input and every `resize`, then `screenshot`. Without it you see the frame before the change.
- `move` gives hover without a click (tooltips, hover styles); `press`, `move`, `release` give a drag with control over
  every step. Pointer commands use the pointer native to the app's platform (mouse on desktop, finger on Android and
  iOS); `--pointer finger` emulates touch on desktop. The GUI starts in the same mode and switches with M/T.
- Touch gestures (`long-press`, `fling`, `pinch`, `rotate`, `touch`) always use fingers and return when the last
  finger is lifted. After a `fling` the list keeps scrolling: `wait-idle` before the screenshot. Two-finger gestures
  reach views built on `A2FingerTransformArea`; elsewhere the fingers are just separate pointers.
- In T mode of the GUI, holding the finger still for half a second is a long press, as on a phone.
- To check responsive layouts, `resize` to a few sizes (a phone-like 360x740, a narrow desktop, a wide one) and take a
  screenshot of each. A size below the window's minimum or above 16384 is clamped; the result says to what.
- `scale 2` (or 0.75, 1.5, ...) shows the app as on a screen with another pixel density without changing the window
  size in pixels, unless the contents no longer fit: then the window grows to their minimum and keeps that size after
  `scale reset`, which returns to the system scale. The GUI has the same as the percentage next to the size.
- Read `logs --level warn` when something does not react: failed bindings, ASS errors and exceptions land there.

### Known gaps

- Native dialogs (file pickers, message boxes) are drawn by the OS, not by AUI: they are absent from `tree` and
  screenshots and don't take injected input. An agent that opens one is stuck until a human closes it. Avoid them in
  the flows an agent drives, or expose the action as a function (`ARemoteDebug::registerFunction`) that takes the path
  directly. Don't click buttons that open a browser or a file picker in an environment the user can see.
