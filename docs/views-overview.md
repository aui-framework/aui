# Views overview

<!-- aui:index_alias aui::views -->

Start with AUI components. When one needs project-specific behavior, copy its implementation into your
own namespace. Keep the rest of the kit through individual using declarations.

Copy [Theme.h](https://github.com/aui-framework/aui/blob/master/examples/ui/design_system/Theme.h)
alongside `Button.h`. The theme separates typography in points from layout in density-independent pixels.
The [Prism example](prism-design-system.md) includes both files and the finished screen.

<!-- aui:snippet examples/ui/design_system/Button.h projectButton -->

See [ui-building-overview] for an example that uses this button in a gradient editor.

## Actions

{{% group("views_actions") %}}

## Indication

{{% group("views_indication") %}}


## User Input

{{% group("views_input") %}}

## Containment

{{% group("views_containment") %}}

## Arrangement

{{% group("views_arrangement") %}}

## Other

{{% group("views_other") %}}
