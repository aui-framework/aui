# Minimal UI Template with Assets

<!-- aui:example ui -->
Minimal UI boilerplate template with [aui-assets].

![](imgs/minimal-assets-template.png)

## Source Code
### Project Structure


```mermaid
graph TD
    A[project_template_assets_ui] --> B[CMakeLists.txt]
    A --> C[src/]
    C --> D[MainWindow.h]
    C --> E[MainWindow.cpp]
    C --> F[main.cpp]
    A --> G[assets/img/]
    G --> H[logo.svg]
```

---
### CMakeLists.txt
```cmake
# Standard routine
cmake_minimum_required(VERSION 3.16)
project(project_template_assets_ui)
set(AUI_VERSION v8.0.0-rc.8)

# Use AUI.Boot
#
# Download aui.boot.cmake (one-time):
#   curl https://raw.githubusercontent.com/aui-framework/aui/refs/heads/master/aui.boot.cmake -o aui.boot.cmake
#
# Or use CLI mode:
#   cmake -P aui.boot.cmake update
#
include(aui.boot.cmake)

# import AUI
auib_import(aui https://github.com/aui-framework/aui
        COMPONENTS core views
        VERSION ${AUI_VERSION})


# Create the executable. This function automatically links all sources from the src/ folder,
# creates CMake target and places the resulting executable to bin/ folder.
aui_executable(${PROJECT_NAME})

# Link required libs
aui_link(${PROJECT_NAME} PRIVATE aui::core aui::views)

aui_compile_assets(${PROJECT_NAME})
```

### src/MainWindow.h

```cpp
#pragma once

#include <AUI/Platform/AWindow.h>

class MainWindow: public AWindow {
public:
    MainWindow();
};
```
### src/MainWindow.cpp
```cpp
#include "MainWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ALabel.h>
#include <AUI/View/AButton.h>
#include <AUI/Platform/APlatform.h>
#include <AUI/View/ADrawableView.h>

using namespace aui;
using namespace ass;

MainWindow::MainWindow() : AWindow("Project template app", 300_dp, 200_dp) {
    setContents(
        Centered {} += {
          Vertical {} +=
          {
            Centered {} +=
            {
              Icon { .modifier = FixedSize { 64_dp }, .url = ":img/logo.svg" },
            },
            Centered {} +=
            {
              Label { .text = "Hello world from AUI!" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://github.com/aui-framework/aui"); } } +=
            {
              Label { .text = "Visit GitHub repo" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://aui-framework.github.io/"); } } +=
            {
              Label { .text = "Visit docs" },
            },
            Button { .onClick = [] { APlatform::openUrl("https://github.com/aui-framework/aui/issues/new"); } } +=
            {
              Label { .text = "Submit an issue" },
            },
          },
        });
}
```

### src/main.cpp
```cpp
#include <AUI/Platform/Entry.h>
#include "MainWindow.h"

AUI_ENTRY {
    _new<MainWindow>()->show();
    return 0;
};
```

This example is located outside AUI's source tree. Checkout its
[repository](https://github.com/aui-framework/example_assets_ui).

