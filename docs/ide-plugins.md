# IDE Plugins

AUI project offers extensions for common IDEs to improve user experience and quality-of-live during development of AUI
applications.

## CLion

![](imgs/Screenshot_20241214_141311.png)

- [JetBrains marketplace](https://plugins.jetbrains.com/plugin/26118-aui-framework-support)
- [Releases](https://github.com/aui-framework/ide-plugin-clion/releases)
- [Source code](https://github.com/aui-framework/ide-plugin-clion)

Paste this into a C++ source file in a configured AUI project. In CLion, place the cursor on
`aui::Label` and use **Go to Declaration** to open its definition.

```cpp
#include <AUI/View/ALabel.h>

_<AView> greeting() {
    return aui::Label { .text = "Hello" };
}
```
