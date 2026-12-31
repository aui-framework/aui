# Logging

These changes apply to revisions that include [PR #830](https://github.com/aui-framework/aui/pull/830).

Rebuild all modules that use the logger. Apply the same change to every log level.

In AUI 7, `info`, `warn`, `err` and `debug` are static. Even `audit.info("Export")` writes to the global
logger. To select a separate logger, AUI 7 requires its instance method `log`.

```cpp
// AUI 7
ALogger::info("Export") << "Started";
ALogger audit("audit.log");
audit.log(ALogger::INFO, "Export") << "Wrote report";
```

In AUI 8, `aui::logger()` returns the application's shared `ALogger&`. All logging methods act on
the object to the left of the dot. A local logger writes only to the sinks you give it.

```cpp
// AUI 8
aui::logger().info("Export") << "Started";
ALogger audit {
    _new<ALogger::FileSink>("audit.log"),
};
audit.info("Export") << "Wrote report";
```

Add `_new<ALogger::ConsoleSink>(),` to the same list to send audit entries to stdout too.
To copy **global** entries to a second file instead, call
`aui::logger().addSink(_new<ALogger::FileSink>("copy.log"))`. A separate logger has its own level settings.

| AUI 7 | AUI 8 |
|---|---|
| `ALogger::warn(tag)` | `aui::logger().warn(tag)` |
| `ALogger::global().info(tag)` | `aui::logger().info(tag)` |
| `ALogger::setLogFileForGlobal(path)` | `aui::logger().setLogFile(path)` |
| `ALogger audit(path)` | `ALogger audit { _new<ALogger::FileSink>(path) }` |

## Check the destination

Review calls of the form `audit.info(tag)` individually. They may still compile while changing destination.
Write one distinct message through each logger and check which files receive it. Check existing files too.
The old file constructor also wrote to the platform output. Include `ConsoleSink` to keep stdout on desktop.
File sinks append by default. To preserve the previous truncation behavior, pass
`ALogger::FileSink::Options { .truncate = true }` as the second constructor argument.

To silence individual slow callbacks while keeping queue and frame diagnostics, use
`aui::logger().setLogLevel("aui.ui.task", ALogger::OFF);` or launch with `AUI_LOG=aui.ui.task=off`.
