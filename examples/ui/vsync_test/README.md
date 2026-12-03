# VSync test

<!-- aui:example ui -->

OpenGL example for changing VSync on an open window. The view continuously
redraws and reports its frame rate.

On Linux, set `AUI_PA=x11` to select the GLX backend:

```sh
AUI_PA=x11 ./build/bin/aui.example.vsync_test
```

Use **Toggle VSync** to enable or disable VSync for all supported OpenGL windows.
Each window applies the request when it redraws and reports the mode it read
back. The status updates with each FPS sample and shows both values if the
reported mode differs from the request. If VSync control is unsupported, the
button logs the error as a warning. Measured FPS counts application redraws.

Use **Duplicate** to open a second window. The new window uses the current VSync
request and measures its own FPS.
