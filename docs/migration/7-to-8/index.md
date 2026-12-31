# Migrating from AUI 7 to AUI 8

This guide compares AUI 7.1.2 with AUI 8. The [component changes in PR #666](https://github.com/aui-framework/aui/pull/666)
affect how you build and style a screen. The release also changes string storage, window creation and measurement.
**Review stored text offsets even if your project compiles.** An offset that used to count UTF-16 code units now
counts UTF-8 bytes.

## Start with the build

1. Select the AUI 8 revision you intend to ship. Use C++20 and, on MSVC, the v143 toolset from Visual Studio 2022
   or newer. See [Getting started](../../getting-started.md).
2. Configure a fresh build directory. Rebuild the application and libraries that exchange AUI types across a
   binary boundary. The representation of types such as `AString` has changed.
3. Port one window at a time. Existing views and new components can be siblings. Start with the root container,
   then migrate its controls and callbacks.

If your code uses a dependency that AUI previously supplied, check your includes and link targets.
AUI uses GLAD for OpenGL loading and Mbed TLS for `aui.crypt`. Projects that call GLEW or OpenSSL directly
need to account for those dependencies separately.

For Android builds, update the Kotlin platform library and the native binaries together. The keyboard
bridge now passes the bounds of the active editor. Remove any workarounds that apply display density
to `_dp` twice, then check the layout on a high-density device. See [Android](../../android.md).

## Choose a migration guide

| If your project uses… | Start here |
|---|---|
| Declarative views, styles, animations or custom layouts | [UI DSL](ui-dsl.md) |
| Window styles, dialogs or custom title bars | [Window initialization](window-init.md) |
| `ALogger` or custom log files | [Logging](logging.md) |
| Text offsets, substrings or character events | [Strings and character input](strings.md) |
| Smart pointers, `AFuture`, coroutines, `async` or `ui_thread` | [Ownership and background tasks](async.md) |

## Verify the port

Check a window with padding on the root, a modal dialog, a list after appending a page and a text field
with accented characters and emoji. Click a button and press Enter to activate a default button, then close the window with
background work outstanding. These checks cover behavior that can change even after the compiler is satisfied.

If you use a separate logger, check which file receives each message. Calls such as `audit.info(tag)`
can still compile after the upgrade and write to a different destination.
