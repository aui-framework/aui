# Retained and immediate UI

This page describes specifics and differences of retained and immediate mode UIs, and how the latter was adopted to AUI.

## Retained Mode UI { #retained_ui }

Retained Mode UI is the traditional approach to building user interfaces that most developers are familiar with. In this
model, UI elements are created and persist in memory as a tree or graph structure. Think of it like arranging furniture
in a room - once you place the elements, they stay there until explicitly moved or removed.

```cpp
class MainWindow: public AWindow {
public:
    MainWindow() {
        setContents(Centered {
            // pain point: has to set initial value
            // pain point: has to use scary statements
            // instead of invoking a contract that
            // explicitly describes what the view
            // expects to receive and give
            mButton = _new<AButton>("0") AUI_LET {
                connect(it->clicked, me::increase);
            },
        });
    }
    
    void increase() {
        // pain point: has to manually maintain view's
        // state
        // pain point: has to somehow put together
        // business logic and UI state updates
        mButton->setText("{}"_format(++mCounter));
    }

private:
    _<AButton> mButton;
    int mCounter = 0;
};
```

When you create a button or a window in retained mode, it continues to exist even when not visible, maintaining its
state, properties, and position. This approach is what powers most desktop applications, web browsers, and mobile apps.
Systems like Qt Widgets, GTK, Swing, WinAPI, or the HTML DOM are classic examples of retained mode UIs.

## Immediate Mode UI { #immediate_ui }

Immediate Mode UI takes a radically different approach. Instead of maintaining persistent UI elements, it rebuilds the
entire interface from scratch every frame. Imagine having to redraw everything on a whiteboard multiple times per
second - that's essentially what immediate mode UI does.

This approach, popularized by libraries like Dear ImGui, is particularly prevalent in game development and debugging
tools. The UI is described procedurally, with the application explicitly controlling the state. Rather than creating a
button that persists in memory, you essentially say "draw a button here" every frame, and if it's clicked, react
immediately.

```cpp
// Create a window called "My First Tool", with a menu bar.
ImGui::Begin("My First Tool", &my_tool_active, ImGuiWindowFlags_MenuBar);
if (ImGui::BeginMenuBar())
{
    if (ImGui::BeginMenu("File"))
    {
        if (ImGui::MenuItem("Open..", "Ctrl+O")) { /* Do stuff */ }
        if (ImGui::MenuItem("Save", "Ctrl+S"))   { /* Do stuff */ }
        if (ImGui::MenuItem("Close", "Ctrl+W"))  { my_tool_active = false; }
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}

// Edit a color stored as 4 floats
ImGui::ColorEdit4("Color", my_color);

// Generate samples and plot them
float samples[100];
for (int n = 0; n < 100; n++)
    samples[n] = sinf(n * 0.2f + ImGui::GetTime() * 1.5f);
ImGui::PlotLines("Samples", samples, 100);

// Display contents in a scrolling region
ImGui::TextColored(ImVec4(1,1,0,1), "Important Stuff");
ImGui::BeginChild("Scrolling");
for (int n = 0; n < 50; n++)
    ImGui::Text("%04d: Some text", n);
ImGui::EndChild();
ImGui::End();
```

![](imgs/191055698-690a5651-458f-4856-b5a9-e8cc95c543e2.gif)

This approach is convenient for dynamic interfaces, at the cost of reevaluating layout each frame and drawing everything
from scratch.

## Practical Implications

Immediate mode UI can't be really used in most applications due to high resource consumption, especially on mobile
platforms. However, the expressiveness and stateless approach give significant benefits in terms of software
development speed.

Modern UI frameworks (SwiftUI, QML, Jetpack Compose, including AUI) actually represent a hybrid approach that blends
concepts from both retained and immediate mode UIs. They're often called "declarative UI frameworks".

These frameworks create what appears to be an immediate-mode-like developer experience while maintaining
retained-mode-like performance benefits.

With declarative syntax, the code style feels similar to immediate mode - you describe what you want the UI to look like
at the given moment, rather than how to change it.

<!-- aui:snippet examples/7guis/counter/src/main.cpp counter -->

## How AUI keeps the interface up to date

A component describes a view. For example, `aui::Button` is a C++20 aggregate. AUI calls its static
`render` function when it needs the live view. A label bound with `AUI_REACT` updates when the counter
changes. The button and its click handler stay alive across updates.

<!-- aui:component aui.views/src/AUI/View/AButton.h Button_component -->

See [ui-building-overview] for the steps to create a project-specific button.
