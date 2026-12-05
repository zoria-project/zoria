# AERO primitives (PRESETS 6.15, phase 1)

`GlassSurface`, `GlossButton`, `Orb`, `GlowIcon`, `Balloon` in `components/`. This page shows them together.

    REVISH_BLUR_PROBE_PATTERN=1 qs -p tests/aero-primitives     # striped background so the blur is visible

`reference.png` is the headless Hyprland 0.56.2 render (scale 2): the glass bar blurs the stripes behind it,
with tint, gradient, diagonal band and light/dark borders; the orb overlaps the bar's top edge by 7 px.
`components` and `config` here are symlinks to the shell's, so `qs.components` resolves.

Blur is requested by the window, not the component: `BackgroundEffect.blurRegion: glass.blurRegion`.
On Wayfire the adapter's `blur_by_default` namespace rule blurs the whole surface instead.
