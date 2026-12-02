# VSync test

<!-- aui:example ui -->

OpenGL example for changing VSync on an open window. The view continuously
redraws and reports its frame rate.

On Linux, set `AUI_PA=x11` to select the GLX backend:

```sh
AUI_PA=x11 ./build/bin/aui.example.vsync_test
```

Use **Toggle VSync** to alternate between requests to enable and disable VSync
in the same window. The status updates on the next frame and shows whether the
context supports VSync control and the mode it reports. If that mode differs from
the request, the status shows both values. The button is disabled when VSync
control is unsupported. Measured FPS counts application redraws.
