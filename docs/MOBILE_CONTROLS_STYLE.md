# Mobile control skin

The gameplay HUD uses compact circular controls, with Pause/Edit/Camera at the
upper left, utility actions at the upper right, and the primary attack at the
lower right. Defaults follow the supplied landscape reference; existing custom
positions, sizes and opacity still override them. No saved layout is reset.
Control IDs, actions and input dispatch are unchanged. Hit circles follow the
new visual defaults; Settings, the main menu and pause-menu contents are separate.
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

Gameplay controls use smoked translucent circles with narrow aged-metal rims,
parchment glyphs (`#e8d4bc`) and blood-red accents (`#d91d2a`). The discipline
selector uses an ankh; weapons use a pistol and character uses a bust. The
terminal toolbar keeps its plates and existing Hack behaviour. The Edit label
is replaced by a compact pencil beside Pause. No reference artwork is modified.

## States

- **Normal:** charcoal with an aged-metal edge and pewter glyph.
- **Pressed:** a dark wine inset and narrow crimson illumination, with no
  size change, layout shift or animated outer glow.
- **Selected:** the normal control with a thin crimson indicator. Existing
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
