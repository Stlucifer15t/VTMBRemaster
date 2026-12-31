# Mobile control skin

This is an appearance-only pass over the touch HUD, terminal toolbar, in-game
layout editor and Android settings controls. It does not change control IDs,
positions, layout defaults, saved layout values, hit tests or input dispatch.
The floating analog's background and thumb retain the previous raster artwork.

## Visual tokens

| Role | Color |
| --- | --- |
| Background | `#0d0f12` |
| Plate | `#171a1f` |
| Text / icon | `#ddd9d1` |
| Secondary text | `#a09c98` |
| Aged metal | `#55514d` |
| Crimson | `#8b2736` |

Small clipped corners, directional metal bevels and two restrained corner
engravings replace the circular button ornaments. Icon silhouettes remain
recognizable. Typography retains the existing sizes, layout and available game
fonts: readable compact labels rather than decorative gothic lettering.

## States

- **Normal:** charcoal with an aged-metal edge and pewter glyph.
- **Pressed:** a dark wine inset and narrow crimson illumination, with no
  size change, layout shift or animated outer glow.
- **Selected:** the normal plate with a thin crimson indicator. Existing
  crouch/discipline state, picker selection and editor selection supply it.
- **Disabled:** a subdued border and muted glyph/text. This only reflects
  existing availability (such as Hack outside a password prompt); it never
  changes whether an action is accepted.

The GLES/Vulkan touch HUD uses one startup-generated atlas containing all four
states. Buttons still draw one atlas quad each. Native Android widgets use a
shared state-aware drawable. Their listeners and layout dimensions are unchanged.

## Checks

- `tests/test_touch_art.cpp`: stable icon ordinals, valid atlas cells,
  transparent gutters, distinct states, muted disabled artwork and unchanged
  analog tiles across states.
- `tests/touch_input_standalone.cpp`: existing synthetic SDL input regressions.
- `GameSettingsDialogTest`: existing Apply/Cancel/settings behaviour plus
  native drawable-state rendering and unchanged drawable bounds on API 26/35.
- During development the analog tiles are also compared pixel-for-pixel against
  the preceding committed atlas, not just against the new state variants.

## Render scaling is separate

Android's Video **Resolution** choices are generated at 100%, 75%, 50%, 35% and
25% of the display dimensions. They are independent of visual presets and are
currently labelled with pixel dimensions, not a separate percentage slider.
The current implementation scales the full rendered frame, including the HUD.
This skin does not alter that behaviour or add a render-scale setting.
