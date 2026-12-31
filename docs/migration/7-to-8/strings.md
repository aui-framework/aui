# Strings and character input

AUI 7 stored `AString` as UTF-16. In AUI 8, `length()`, `find()`, `substr()`, `insert()` and `erase()`
use byte offsets. Use `utf8()` for Unicode code points. A displayed character can span multiple code points.
Convert explicitly with `toUtf16()` at a UTF-16 API boundary.

```cpp
#include <AUI/Common/AString.h>

AString firstCodePoint(const AString& text) {
    if (text.empty()) {
        return {};
    }
    return AString(text.utf8().substr(0, 1).bytes());
}
```

## Check offsets and lifetimes

For `AString text = "é!";`, `text.length()` is 3 and `text.utf8().length()` is 2. Also audit
`auto part = text.substr(...);`. It now stores a non-owning `AStringView`. Use `AString part = text.substr(...);`
if the result must survive a change to the original string or its destruction. Update character event overrides
from `onCharEntered(char16_t)` to `onCharEntered(AChar)`. See [Working with text](../../core-strings.md).
