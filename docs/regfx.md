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

Not supported: Android, iOS, Emscripten, the GTK platform abstraction (Wayland through GTK).

## Building

regfx is optional and disabled by default:

```
cmake .. -DAUI_REGFX=TRUE
```

AUI.Boot imports regfx from <https://github.com/aui-framework/regfx>. To use another location (i.e., a local
checkout) or version, set `AUI_REGFX_URL` and `AUI_REGFX_VERSION`:

```
cmake .. -DAUI_REGFX=TRUE -DAUI_REGFX_URL=/path/to/regfx -DAUI_REGFX_VERSION=master
```

## Using

```cpp
ARenderingContextOptions::set({
  .initializationOrder = {
    ARenderingContextOptions::Regfx {},   // the API native for the platform
    ARenderingContextOptions::OpenGL {},  // fallback
  },
});
```

`ARenderingContextOptions::Regfx::api` selects the graphics API explicitly. `AUTO` is Direct3D 12 on Windows,
Metal on macOS and Vulkan elsewhere. See `examples/ui/regfx`.

## Differences from the OpenGL renderer

- `ACanvas` is implemented directly on top of `regfx::Canvas`.
- Custom shaders (`ACustomShaderBrush`), `Backdrop::LiquidFluid` and `enqueueGlCallback` are not supported; a warning is
  logged once.
- Subpixel text is drawn as grayscale.
- Frames are rendered into an intermediate texture of the window size, then copied to the swapchain.
  `makeScreenshot` reads that texture back.
