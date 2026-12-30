# Custom window titlebar blur

<!-- aui:example ui -->
Window with extended decoration, whose titlebar blurs the contents scrolled under it.

![](imgs/Screenshot_20261017_082728.png)

The window overlays an [aui::Titlebar] on an [aui::ScrollArea] using [AStackedLayout].

## How it works

The window stacks two layers:

1. The content layer contains a spacer whose height follows the window's top safe-area inset, followed by the scroll area.
   The inset keeps the first visible content below the native window controls.
2. The overlay contains the title bar and an expanding spacer. The title bar uses a translucent background
   and [ass::Backdrop] with a Gaussian blur.

The example sets `AOverflow::VISIBLE` on the scroll area's `.scroll-viewport`. The content can slide
under the title bar, where the backdrop blurs it.
