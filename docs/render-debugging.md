# Debugging rendering

## Capturing a frame (gntrace)

RenderDoc does not capture OpenGL on macOS. AUI captures a frame itself, at the level of GL calls: every GL call of the
process (AUI's, and the application's own GL code, as long as it goes through `<AUI/GL/gl.h>`) is written down for one
frame. The result is a folder that is a program drawing the same frame. The capture is part of `aui::dev_extras` and
works in applications that start the remote agent ([ARemoteDebug::start], see [agentic-development]):

```bash
aui-remote cli capture --pid <pid> [--path frame.gntrace] [--draws]
cd frame.gntrace && cmake -B build && cmake --build build && build/replay
```

| File | Contents |
|---|---|
| `trace.h` | `traceSetup()`: the objects the frame uses and the GL state before the frame; `traceFrame()`: the frame, one statement per GL call |
| `textures/`, `buffers/`, `shaders/`, `blobs/` | contents of the objects and of client memory passed to GL; textures are PNG when PNG holds them exactly |
| `debugee-reference.png` | the frame of the application |
| `draws/NNNN.png` | the target after each draw (`--draws`; slow and big, a few MB per draw) |
| `functions.h`, `main.cpp`, `CMakeLists.txt` | the replay host (SDL3, through AUI.Boot) |

`replay` compares its frame with `debugee-reference.png` and, with `--draws`, the target after each draw with
`draws/`, naming the first draw that differs (`replay-draws/NNNN.png`, `diff.png`). A frame that does not replay exactly
is a bug of the capture.

Reading `trace.h`:

- Objects are variables named after the application's GL names (`tex_17`, `prog_3`, `fb_2`); the window is `gDefaultFb`.
  Labels set with `glObjectLabel` are in comments.
- Debug groups (`glPushDebugGroup`) become `// name` + `{ ... }` blocks. They are recorded even if the driver has no
  `KHR_debug`.
- Uniforms are looked up by name: `uniform(prog_3, "color")`.
- `checkpoint(n, width, height)` follows each draw; grep for it to count draws, or to find draw `n` reported by
  the replay.
- `// ERROR: GL_INVALID_OPERATION in the application` marks calls that failed in the application itself.
- `// UNSUPPORTED` marks calls the trace can't replay (e.g., vertex arrays in client memory).

Hooks are installed only for the captured frame, except a few rarely called functions (shader sources, labels) whose
data the trace needs from before the frame. These are installed by [ARemoteDebug::start]: start the agent before the
first window, otherwise the sources of shaders compiled before it are unknown to the trace. Applications without
`aui::dev_extras` have none of this: `aui.views` only calls `gl::IOpenGLObserver`. The hooks are generated from glad.h
by `aui.dev_extras/tools/gntrace/gen_hooks.py`; functions with pointer arguments are hooked by hand in
`GlTraceCustomHooks.cpp`.
