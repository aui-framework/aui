# regfx renderer

[regfx](https://github.com/aui-framework/regfx) is a GPU 2D vector renderer. AUI can use it as an additional renderer
next to the default OpenGL one. regfx draws shapes analytically (no ADrawList batching) and supports modern graphics
APIs: Direct3D 12, Vulkan, Metal, OpenGL and OpenGL ES.

| API         | Platforms        | Status                                                  |
|-------------|------------------|---------------------------------------------------------|
| Vulkan      | Linux (X11)      | verified                                                |
| OpenGL      | Linux (X11)      | verified                                                |
| OpenGL ES   | Linux (X11)      | verified (GLX_EXT_create_context_es2_profile)           |
| Vulkan      | Windows          | written, not verified                                   |
| Direct3D 12 | Windows          | written, not verified                                   |
| OpenGL      | Windows, macOS   | written, not verified                                   |
| OpenGL ES   | Windows          | written, not verified (needs WGL_EXT_create_context_es2_profile) |
| Metal       | macOS            | written, not verified                                   |
| OpenGL, OpenGL ES | Linux (GTK: `AUI_PA=gtk4`, `adw1`) | verified                      |

Not supported: Android, iOS, Emscripten.

GTK composites windows itself and takes frames as OpenGL textures, so under the GTK platform abstraction regfx has no
Vulkan. `GraphicsApi::AUTO` is whichever of OpenGL and OpenGL ES GDK prefers; the log tells which one:
`regfx (OpenGL ES) is ready`. The default priority list needs no changes there.

## Building

regfx is built by default on Linux, Windows and macOS; on other platforms only the software renderer of ARender is available. To build without
it:

```
cmake .. -DAUI_REGFX=FALSE
```

AUI.Boot imports regfx from <https://github.com/aui-framework/regfx>. To use another location (i.e., a local
checkout) or version, set `AUI_REGFX_URL` and `AUI_REGFX_VERSION_OVERRIDE`:

```
cmake .. -DAUI_REGFX_URL=/path/to/regfx -DAUI_REGFX_VERSION_OVERRIDE=master
```

## Using

Select the renderer and the graphics API for the whole application:

```cpp
AUI_ENTRY {
    ARenderingContextOptions::selectRendering(ARenderingContextOptions::Renderer::REGFX,
                                              ARenderingContextOptions::GraphicsApi::VULKAN);
    // ...
}
```

Call it before the first window is created. The selection is final: there is no fallback to another renderer or graphics
API. `GraphicsApi::AUTO` is Direct3D 12 on Windows, Metal on macOS and Vulkan elsewhere (see above for GTK). The software renderer of ARender
(the CPU fallback) is selected with `Renderer::ARENDER`.

For a priority list with fallbacks, use `ARenderingContextOptions::set` with `ARenderingContextOptions::Regfx {}`
entries. When AUI is built with `AUI_REGFX`, the default priority starts with regfx. The log tells which renderer a
window uses: `Renderer: regfx / Vulkan`, `Renderer: ARender / Software`. See `examples/ui/regfx`.

## Text

Drawing text is the renderer's job (`ACanvas::newMultiStringCanvas`), and so is measuring it: `aui::ITextEngine`
answers `AFontStyle::getWidth` and `AFontStyle::getSpaceWidth`, and the renderer in use installs its own engine, so
layouts, cursors and selections match what is on the screen. `AFont` only describes a font file. The FreeType glyph
rasterizer and the glyph atlas are internals of ARender (`AUI/Render/ARender/Text`).

## Differences from ARender

- `ACanvas` is implemented directly on top of `regfx::Canvas`.
- `Backdrop::LiquidFluid` and `ACustomShaderBrush` are not supported; a warning is logged once.
- `Blending::INVERSE_SRC` is exact for solid colors. `Blending::INVERSE_DST` is exact for black and white sources
  (carets, selections).
- Text is drawn by regfx: HarfBuzz shaping, bidi, font fallback and its own glyph atlas, grayscale instead of
  subpixel. Widths differ from ARender's, so lines may wrap elsewhere. [AText] and [ATextArea] still place words left
  to right, so a right-to-left sentence comes out in the wrong word order. Color emoji are not drawn.
- Frames are rendered into an intermediate texture of the window size, then copied to the swapchain.
  `makeScreenshot` reads that texture back.

### enqueueGlCallback

With OpenGL and OpenGL ES, `ACanvas::enqueueGlCallback` works: regfx renders everything recorded so far, then the
callback runs with a framebuffer of the window texture bound (viewport and scissor box of the current clip are set),
and the rest is drawn over it. Raw OpenGL functions are available (AUI loads them for the regfx context). Every callback
splits the frame in two submissions, so use it rarely. A callback is skipped (with a warning) with other graphics APIs
and inside of a mask, layer or backdrop.
