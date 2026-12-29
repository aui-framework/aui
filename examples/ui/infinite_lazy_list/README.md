# Infinite Lazy List

<!-- aui:example ui -->
[AUI_FOR] displays a feed that loads another page when the spinner becomes visible.
The spinner can redraw many times during one request. The `loading` flag prevents duplicate requests,
and a weak pointer lets the user close the window while the worker is sleeping.

<!-- aui:snippet examples/ui/infinite_lazy_list/src/main.cpp loadPage -->

The model keeps every downloaded item. AUI releases the **views** that move far outside the viewport.
Here the generated item names are unique and stable, so the list can use them as keys across page appends.

<!-- aui:snippet examples/ui/infinite_lazy_list/src/main.cpp lazyList -->
