# Devtools

Devtools is a UI set of tools integrated in `aui.views` and thus in every AUI application. The devtools window can be
invoked by hitting `CTRL+SHIFT+I` or `CTRL+F12` on AUI-based application (debug only).

![](imgs/Screenshot_20241212_064123.png)

Build this window in Debug mode and press ++ctrl+f12++. Select the label in the Layout tab to inspect its parent button.

<!-- aui:snippet examples/ui/button1/src/main.cpp AButton_example -->

## Layout tab

The most notable functionality of devtools is the `Layout` tab. Here you can discover your view hierarchy and check
which [ASS](ass.md) rules were applied to your view.

You can hold `CTRL` and hover over your application to peek views:

![](imgs/Screenshot_20241212_064400.png)


## Driving the application from an agent

See [agentic-development] to let an AI agent look at the running application, click and type.
