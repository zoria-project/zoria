# Background blur probe

This isolated window checks phase 0 of `PRESETS.md` §6.15. It does not
change the running desktop or compositor configuration.

Run `qs -p tests/blur-probe` in a Hyprland session and in a Wayfire session.
Move a high-contrast window behind both halves of the probe. The halves use
the same colour and opacity. The left half requests blur through
`BackgroundEffect.blurRegion`; the right half does not. Record the compositor
version, its blur settings, a screenshot, and whether the left half visibly
blurs the moving window more than the right half.

For an isolated compositor test, set `REVISH_BLUR_PROBE_PATTERN=1` before
starting the probe. It draws alternating dark and light stripes on its own
background layer, so the two halves can be compared without another app.

For Wayfire, test the protocol path first without a rule that blurs this
namespace. Then run `python3 tests/blur-probe/run_nested.py wayfire
/tmp/wayfire-rule.png --wayfire-rule` to try the stock `blur_by_default`
matcher for layer-shell views. A rule may blur both halves, so it does not
prove protocol support.

## Observed on this host, 2026-10-01

Quickshell 0.3.1, Hyprland 0.56.2 and Wayfire 0.11.0 were tested in nested
sessions with temporary configurations. Run with `python3
tests/blur-probe/run_nested.py hyprland /tmp/hyprland.png` and the matching
`wayfire` command. The images are saved in `.work/blur-verification/`.

| Compositor | Protocol advertised | Left/right stripe edge difference | Result |
|---|---|---:|---|
| Hyprland 0.56.2 | yes | 0.44 / 7.25 | Blur works behind the shell layer |
| Wayfire 0.11.0 | no | 7.25 / 7.25 | No protocol blur |
| Wayfire 0.11.0 with `blur_by_default = type is "layer-shell"` | no | 7.25 / 7.25 | This rule did not blur the shell layer |

The edge difference is mean adjacent-pixel luminance difference at y=630
inside the two halves; lower means smoother stripes. 
### Wayfire rule path (headless Wayfire on the NVIDIA render node, `WLR_RENDERER=gles2`)

`[blur] blur_by_default = app_id contains "blur"` **does** blur the layer surface: the layer namespace is the
view's `app_id`. It blurs the whole surface (both probe halves), because the rule ignores the requested region.
`type is "overlay"`, `role is "desktop_environment"`, `layer is "top"` and `type is "unmanaged"` do not match
layer-shell surfaces. The `blur` plugin needs GLES2; with pixman it logs "requires GLES2 support".
So on Wayfire, glass surfaces get a per-namespace rule from the adapter, and region masks are not honoured.
