# AUI Framework

Welcome to AUI framework documentation!

AUI is cross-platform high performance efficient module-based framework for developing and deploying hardware accelerated graphical desktop applications
using modern C++20.

![demo](imgs/Screenshot_20241212_064400.png)

The project is inspired by Qt and aims to provide developers with the best possible experience (including, but not limited
to: dependency management, packaging, ui building, styling, debugger visualizing) with pure C++, without custom
programming languages and external compilers.

## A window with a button

AUI components build native view trees. Start with `aui::Button` and `aui::Label` in your application's
entry point. See [getting started](getting-started.md) for project setup.

```cpp
#include <AUI/Common/AProperty.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ALabel.h>

AUI_ENTRY {
    using namespace aui;

    auto window = _new<AWindow>("Hello, AUI", 320_dp, 180_dp);
    auto count = _new<AProperty<int>>(0);
    window->setContents(Centered {} += {
        Button { .onClick = [count] { *count += 1; } } += {
            Label { .text = AUI_REACT("Clicks: {}"_format(*count)) },
        },
    });
    window->show();
    return 0;
}
```

## Modules

<div class="grid cards" markdown>

-   __aui::core__

    ---

    Main central library

-   __aui::views__

    ---

    UI toolkit

-   __aui::image__

    ---

    Image loading and processing

-   __aui::crypt__

    ---

    OpenSSL wrapper

-   __aui::curl__

    ---

    http(s)/ftp requests

-   __aui::network__

    ---

    TCP/UDP networking library

-   __aui::json__

    ---

    JSON parser

-   __aui::xml__

    ---

    XML parser

-   __aui::uitests__

    ---

    UI testing

-   __aui::audio__

    ---

    Audio recording and playback

-   __aui::updater__

    ---

    Deliver updates on non-centralized distribution methods

</div>
