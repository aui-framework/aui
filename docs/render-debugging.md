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

RenderDoc does not capture OpenGL on macOS. When a broken frame is not reproducible elsewhere, temporary logging in
`ADrawList::add` (pushes and pops of clip rects with the command index, the number of commands culled by the clip rect)
answers "why was this command not drawn" quickly. Print it only for frames where the culled count jumps.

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
