# Examples

Start with a working screen. Each example includes its source files and a build target.

| [Prism](prism-design-system.md) | [Material Design 3](material-design-3.md) |
| --- | --- |
| ![Prism](imgs/examples/prism-design-system/design-system.png) | ![Workshop signup](imgs/examples/material-design-3/workshop.png) |
| Extract a theme and a gradient button. | Combine filled fields, buttons and selection controls. |

See [Animated buttons](animated-buttons.md) to trace a pointer press from input to paint.

## Building the Examples

To build these examples, simply clone [AUI repository](https://github.com/aui-framework/aui) and configure CMake with
`-DAUI_BUILD_EXAMPLES=TRUE`.

=== ":simple-clion: CLion"

     1. Open Settings: ++ctrl+alt+s++.
     2. Go to `Build, Execution, Deployment` > `CMake`.
     3. Add `-DAUI_BUILD_EXAMPLES=TRUE` to `CMake options`.
    
    ![](imgs/Screenshot_20260116_091639.png)

=== ":material-microsoft-visual-studio-code: VS Code"

    1. Open Settings: ++ctrl+comma++.
    2. Search for `CMake Configure Args`.
    3. Press button `Add item`
    4. Enter `-DAUI_BUILD_EXAMPLES=TRUE`.
       
    ![](imgs/getting_started_vscode.png)


=== ":octicons-terminal-16: Terminal"

    ```bash
    git clone https://github.com/aui-framework/aui
    cd aui
    mkdir build
    cd build
    cmake .. -DAUI_BUILD_EXAMPLES=TRUE -GNinja
    cmake --build . --parallel
    cd bin

    # launch any program
    ./aui.example.views
    ```

Some of these examples are located outside <!-- aui:example-file-count 0 --> AUI's build tree; such examples should be
compiled as regular CMake projects.

## App

These examples typically go beyond single-file projects and delve into more substantial applications that showcase how
multiple techniques can be integrated to create nearly production-ready applications. Each example not only demonstrates
specific features of the AUI Framework but also covers practical aspects such as dependency management, data binding and
user interface customization.

{{% examples("app") %}}

## UI

Various UI building samples.

{{% examples("ui") %}}

## Desktop

Desktop-specific examples.

{{% examples("desktop") %}}

## Custom Windowing Toolkits

Examples demonstrating how to integrate AUI with various windowing APIs and systems. These examples show how to embed
AUI within existing applications using different window creation backends.

{{% examples("custom_windowing_toolkits") %}}

## 7GUIs

[7GUIs](https://7guis.github.io/7guis/) is a GUI toolkit benchmark that defines seven tasks representing typical
challenges in GUI programming. In addition, 7GUIs provide a recommended set of evaluation dimensions. As such,
implementations of these tasks can be compared side by side. AUI project provides its own implementations.

{{% examples("7guis") %}}

