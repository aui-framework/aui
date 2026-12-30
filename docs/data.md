# aui::data

!!! failure "Outdated"

    `aui::data` is not maintained. It is excluded from the build (see the commented-out `define_aui_component(data)` in
    the root `CMakeLists.txt`) and its README states that it needs reworking. It depends on APIs that no longer exist in
    `aui::core` (`Autumn`, `AVariant`), so it does not compile against current AUI.

`aui::data` was meant to be a thin SQL access layer. The sources live in `aui.data/src/AUI/Data` and contain:

- `ASqlDatabase` - connection object. `ASqlDatabase::connect` picks a driver by name (`"sqlite"`, `"mysql"`) and
  `query`/`execute` run SQL with positional `?` parameters.
- `ASqlBuilder` - a small query builder (`insert`, `select`, `update`, `remove`, `where`) plus experimental mapping of
  rows to model structs (`AModelMeta`, `ASqlModel`).
- `ASqlBlueprintTable` - schema definition for tables.
- `AMigrationManager` - runs registered migrations once, remembering progress in a key-value table (`AMeta`).
- `SQLException` - error type.

None of these classes carries a documentation comment, so there are no generated reference pages for them, and this
documentation uses SQLite directly in the example below.

Use SQLite directly for new applications. The following function checks whether an existing database opens
in read-only mode. Keep the returned future alive and handle its result without blocking the UI thread.

```cpp
#include <AUI/Common/AString.h>
#include <AUI/Thread/AThreadPool.h>
#include <sqlite3.h>

AFuture<bool> canOpenDatabase(AString path) {
    return AThreadPool::global().async([path = std::move(path)] {
        sqlite3* database = nullptr;
        const int result = sqlite3_open_v2(path.toStdString().c_str(), &database, SQLITE_OPEN_READONLY, nullptr);
        if (database) {
            sqlite3_close(database);
        }
        return result == SQLITE_OK;
    });
}
```

See [sqlite] for the build setup and [core-async] for handling the future's result.
