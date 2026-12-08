# Debugging rendering

This page collects rendering problems that were actually hit and fixed, written as symptom → cause → where to look.
It is meant both for people and for coding agents driving an app through `aui-remote` (see [agentic-development]).

## How a frame is drawn

Knowing the pipeline narrows most bugs down to one stage.

1. `AWindow::redraw` lays out pending views, calls `IRenderingContext::beginPaint` and resets the canvas state.
2. `AWindow::doDrawWindow` takes the window's invalid area. If there is one, only that area is redrawn: a clip is pushed
   and the rest of the window keeps last frame's pixels (see [render-to-texture]). Otherwise the whole window is
   cleared and redrawn.
3. Views do not draw. They *record* commands through `ACanvas` (`ADisplayListCanvas`) into an `ADrawList`. While
   recording, the draw list tracks the current clip rect and **drops commands that fall outside of it**.
4. `endPaint` optimizes the draw list (reorders and batches commands between barriers) and executes it through
   `IRendererBackend` (`OpenGLBackend` or `SoftwareRenderer`) into an offscreen window texture.
5. The window texture is presented to the backbuffer.

Raw OpenGL is allowed only inside `ACanvas::enqueueGlCallback`. The callback runs at step 4, not when it is enqueued.

### Batching

Clips and masks are not stored as commands: each draw command carries the scissor and the masks it is drawn with.
The scissor of a command is made only of the clips that actually cut it, and a rounded clip adds a mask only if the
command reaches its corners. So the backgrounds, borders and text of all cells of a grid share the state and are
merged into one command per kind, even if each cell has `AOverflow::HIDDEN`. Commands are merged across each other as
long as no command between them overlaps, so the painter's order is kept. Barriers that stop batching are
`ACanvas::enqueueGlCallback` and clearing.

Things that still break batches: different textures (each image is a separate draw), masks (a command that reaches
the corners of a rounded clip, or is inside of `AOverflowMask::BACKGROUND_IMAGE_ALPHA`), different transforms (i.e.,
rotated or scaled views), and commands kinds that are not merged (box shadows).

## Telling stages apart

| Observation | Stage |
|---|---|
| `aui-remote screenshot` (a readback of the window texture) shows the problem | recording or execution (2–4) |
| Readbacks are fine, the screen is not | presenting (5) or the platform's swap |
| Commands are missing from the recorded draw list | recording (2–3) |
| Commands are recorded, pixels are wrong | execution (4), backend or GL state |

Flicker is easy to miss on a single screenshot. Record the screen and look for brightness spikes between frames:

```bash
screencapture -x -v -V 4 -R<x>,<y>,<w>,<h> rec.mov
ffmpeg -i rec.mov -vf "scale=160:-1,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=yavg.txt" -f null -
```

The same works with a loop of `aui-remote cli screenshot --scale 0.3` calls: a frame whose average brightness jumps
away from its neighbours is a broken one, and it can be opened at full size.

For "why was this command not drawn", temporary logging in `ADrawList::add` (pushes and pops of clip rects with the
command index, the number of commands culled by the clip rect) answers quickly. Print it only for frames where the
culled count jumps.

## Capturing a frame (gntrace)

RenderDoc does not capture OpenGL on macOS. AUI captures a frame itself, at the level of GL calls: every GL call of the
process (AUI's, and the application's own GL code, as long as it goes through `<AUI/Render/ARender/GL/gl.h>`) is
written down for one frame. The result is a folder that is a program drawing the same frame. The capture is part of
`aui::dev_extras` and works in applications that start the remote agent ([ARemoteDebug::start], see
[agentic-development]). It captures OpenGL and OpenGL ES: ARender, and regfx with `GraphicsApi::OPENGL` or
`GraphicsApi::OPENGL_ES` (see [regfx]); regfx loads GL itself, and while the agent runs AUI gives it functions that go
through AUI's glad. Other graphics APIs (Vulkan, Direct3D 12, Metal) are refused.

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
- Debug groups (`glPushDebugGroup`) become `// name` + `{ ... }` blocks; the GL backend of AUI marks render passes and
  command kinds with them. They are recorded even if the driver has no `KHR_debug`.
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

## Recording canvas calls

A gntrace is what one renderer asked of OpenGL. To compare renderers, or to draw a frame of a user on your computer,
record what the views asked of `ACanvas` instead ([aui::canvastrace::captureFrame]):

```bash
aui-remote cli capture --canvas --pid <pid> [--path frame.canvastrace]
aui-remote play frame.canvastrace --renderer arender --api software --screenshot software.png
```

`play` draws the folder with any renderer and graphics API of the computer it runs on; without `--screenshot` it leaves
the window open. With it, it prints how many pixels differ from `reference.png`, the frame of the application.

| File | Contents |
|---|---|
| `frame.json` | the size, the renderer of the application and the calls, one per line |
| `textures/` | pixels of the textures the calls draw with |
| `fonts/` | font files of the text, as the application loaded them |
| `reference.png` | the frame of the application |

The folder holds the application's text, images and fonts: mind what you send and to whom, fonts have licenses.

What to expect:

- The layout is the application's. Another renderer measures text differently, so with its glyphs words may touch or
  gape; this is not a bug of that renderer.
- Cached offscreen textures of scroll areas are not used: their contents are recorded as calls. Other textures the
  application renders itself (i.e., alpha masks of views) are recorded as pixels.
- `ACanvas::enqueueGlCallback` and custom shader brushes can't be recorded; `unsupported` of `frame.json` counts them.
- Renderers keep the text of prerendered strings and the pixels of uploaded textures only after
  [aui::canvastrace::enable], which [ARemoteDebug::start] calls: start the agent before the first window.

A custom `aui::IPrerenderedString` or a view that caches pixels of its renderer needs to know about recording canvases,
see [aui::ICanvasRecorder].

## Known problems

### Parts of the UI disappear for single frames

The draw list recorded the rest of the frame inside a clip rect much smaller than the window.

- Partial redraw: the invalid area was smaller than what actually changed. A view that redraws every frame (a game
  scene) must keep the whole window invalid. Redraw requests made *while rendering* belong to the next frame;
  `doDrawWindow` takes and resets the invalid area before rendering for that reason.
- A clip pushed by a view and never popped. `AViewContainerBase::drawView` wraps each child in
  `ACanvas::save`/`ACanvas::restore`; code that calls `AView::render` directly has to do the same.
- Canvas state left over from code that drew outside of a frame. The canvas state is reset at the beginning of each
  frame, so such code only breaks itself.

### A transformed view flickers or disappears while it moves

A view with `TransformOffset`, `TransformRotate` or `TransformScale` is shown away from its layout rectangle. Culling in
`AViewContainerBase::drawView` and invalidation in `AView::markPixelDataInvalid` have to use the transformed rectangle:
otherwise a partial redraw clears the area the view is shown at and then skips the view. A new transforming property
implements `IPropertyBase::applyTransform` and gets a slot in `AView::getStyleTransform`. This is independent of the
renderer.

### GTK: epoxy aborts or crashes with a null function when a window is closed or a view is destroyed

GDK's GL context is not current at all times, and GTK changes it when it destroys a window. libepoxy aborts on a GL
call without a context. GPU resources released outside of a frame have to be released under
`GtkGLSurface::contextScope` (regfx: `RegfxRuntime::contextScope`).

### Content drawn by `enqueueGlCallback` is at the wrong place

The callback receives the full transform of the canvas at the moment it was enqueued, view position included. Use
`backend.getProjectionMatrix() * transform`. The callback runs with AUI's target framebuffer bound and the viewport
covering the whole target; query `GL_DRAW_FRAMEBUFFER_BINDING` instead of binding framebuffer 0, which is not the
window anymore.

### A consumer renders correctly alone and wrong next to another instance of itself

Everything a GL callback reads must be captured when the callback is *enqueued*. Global state (a camera, a current
scene, matrices) set during recording is overwritten by whatever was recorded last: two 3D views on one window both
render with the second one's camera. Capture the state into the callback and apply it at the beginning of the callback.

### Text is black / has a dark fringe

- Text color lives in `AFontStyle::color`. A view that draws text must copy `TextColor` into its font style in
  `commitStyle`, otherwise text stays black.
- A text shadow must be prerendered in the shadow's color; drawing the label's prerendered string twice gives a fringe
  of the text color.
- Subpixel text with alpha < 1: the first pass must darken the destination by `coverage * alpha`, not by the coverage.

### `AView::opacity` has no effect

Opacity is a canvas state (`ACanvas::setOpacity`), multiplied into every color recorded afterwards and restored by
`ACanvas::restore`. `drawView` multiplies it by the view's opacity.

### Masks are wrong after nested clips

Every `PushClipRect`/`PushClipRoundedRect` must pop exactly what it pushed. Rect clips with `AClipOp::OP_INTERSECT` are
plain scissor rects and push no mask.

### Something is drawn outside of its clip

A command is drawn without a scissor when its bounding box (`ADrawList::boundingBoxOfCommand`) is inside of the clip.
The bounding box must cover every pixel the backend draws for the command, i.e., the blur padding of a shadow.

### How to see the batches

Count commands per kind before and after `ADrawList::optimize` (`ADrawList::commands`). Fewer draw commands than
recorded ones of a kind means it is batched.
