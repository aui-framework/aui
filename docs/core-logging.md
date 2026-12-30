# Logging

Include `<AUI/Logging/ALogger.h>` from `aui.core`. Use `aui::logger()` for application messages.
A category identifies the source of a message. The same category can appear in more than one file.

```cpp
static const ALogCategory LOG_TAG { "player.decoder" };

aui::logger().info(LOG_TAG) << "Playing " << filename;
aui::logger().warn(LOG_TAG, "Skipped {} frames", count);
```

For occasional messages you can pass a string directly, for example `aui::logger().info("Player") << "Ready";`.
A static category caches which levels the application logger accepts. Changing a rule invalidates the cache.

## Silence slow UI tasks

To suppress the warning about how long an individual callback took, put this near the start of `AUI_ENTRY`:

```cpp
aui::logger().setLogLevel("aui.ui.task", ALogger::OFF);
```

This also skips timing each task. The total processing budget and warnings about the queue, layout and frame
rendering still apply. To do the same without rebuilding the app, set `AUI_LOG=aui.ui.task=off` before launch.

| Category | What it reports |
|---|---|
| `aui.ui.task` | Slow callbacks on the UI thread |
| `aui.ui.queue` | A growing backlog of callbacks |
| `aui.ui.layout` | Slow layout |
| `aui.ui.render` | Slow frame rendering |
| `aui.core.pointers` | Tracking shared pointer instances |

The legacy rule `Performance` covers all five categories. An explicit rule for a listed category takes precedence.

## Select levels

The threshold includes the specified level and all more severe levels. From least to most verbose the settings
are `OFF`, `CRITICAL`, `ERR`, `WARN`, `INFO`, `DEBUG` and `TRACE`. `critical()` reports an error without terminating
the process. Use `ALogger::rank(level)` when comparing levels. The numeric enum values follow historical API order.

```cpp
aui::logger().configure({
    .level = ALogger::WARN,
    .categories = {
        { "player", ALogger::INFO },
        { "player.decoder", ALogger::TRACE },
    },
});
```

The most specific matching rule wins. Names are case-sensitive. A rule for `player` applies to `player.decoder`
but leaves `player2` alone. For repeated names the last rule wins. The application logger reads the environment
once, for example `AUI_LOG=player=info,player.decoder=trace`. Programmatic rules win ties with the environment.
`resetLogLevel("player.decoder")` removes the programmatic override. `configure` replaces all programmatic rules.

By default the application logger includes INFO, enables DEBUG in debug builds and enables TRACE when
`AUI_TRACE` is set. Use `ALOG_DEBUG(LOG_TAG) << expensiveOperation();` or `ALOG_TRACE` to skip evaluating
an expensive expression when disabled. Direct calls skip formatting but C++ still evaluates their arguments.

## Write to another file

A local logger writes only to the sinks in its constructor. This example writes to a file and stdout.

```cpp
ALogger audit {
    _new<ALogger::FileSink>("audit.log"),
    _new<ALogger::ConsoleSink>(),
};
audit.info("Export") << "Wrote report";
```

Local loggers start at INFO with independent rules. Use `audit.isEnabled(LOG_TAG, ALogger::DEBUG)`
to check the local logger. `LOG_TAG.isEnabled(ALogger::DEBUG)` checks the application logger.

To copy application messages to a second file, add a sink to the application logger instead.

```cpp
auto errors = _new<ALogger::FileSink>("errors.log");
aui::logger().addSink(errors, ALogger::ERR);
// ...
aui::logger().removeSink(errors);
```

Both the category and the sink must accept a message. Use `setSinkLevel` to change the sink threshold.
`setLogFile(path)` replaces the first file sink or adds one if necessary. Set it before the first log message to
avoid opening the default temporary file. The default destinations are stdout (Android uses logcat) and a file
except on Emscripten, where the application logger has no default file.

File sinks append and flush each entry by default. To start fresh and buffer less severe entries:

```cpp
using namespace std::chrono_literals;
auto file = _new<ALogger::FileSink>("session.log", ALogger::FileSink::Options {
    .truncate = true,
    .flushOn = ALogger::ERR,
    .flushInterval = 1s,
});
```

The interval is checked on writes. There is no background timer. Call `flush()` explicitly before reading
buffered logs. Use `doLogFileAccessSafe` to close the primary file for the duration of a callback on Windows.

## Receive entries

`ALogger::CallbackSink` accepts a function taking `const ALogger::Entry&`. For custom output, implement
`ALogger::ISink::log` and optionally `flush`. Calls are synchronous and can overlap across threads.
Copy any text you need to keep. Removing a sink allows an in-flight call to finish.

`setFilter` runs after formatting. A false result or an exception drops the message for every destination
on that logger. An exception in one sink leaves other sinks active. Nested logging from a filter or sink on
the same thread is suppressed.

## Migrating from AUI 7

Replace `ALogger::info(tag)` and `ALogger::global().info(tag)` with `aui::logger().info(tag)`.
Apply the same change to the other levels. Replace `ALogger::setLogFileForGlobal(path)` with
`aui::logger().setLogFile(path)`. Rebuild all modules that use the logger.

Replace `ALogger audit(path)` with an explicit list of sinks as above. The old file constructor truncated
the file and also wrote to the platform output. Review existing `audit.info(tag)` calls even if they compile.
In AUI 7 this called a static method and wrote to the application logger. It now writes to the selected instance.
