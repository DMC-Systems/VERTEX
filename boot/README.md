# vertex-boot

Real-time boot animation for VERTEX (OpenGL ES 3.0, C++20). No video, no frame
sequence: every frame is computed from the clock at the native output resolution.

## Integration

Compile `src/boot_animation.cpp` with `src/` and `third_party/` on the include
path, link `GLESv2`, ship `assets/*.png` (e.g. `romfs:/boot`).

```cpp
vertex::boot::BootAnimation boot;
if (!boot.init("romfs:/boot", vertex::boot::Language::German)) { /* go straight to the shell */ }
while (!boot.finished()) {
    glViewport(0, fb_height - h, w, h);
    if (boot.fading()) shell.draw(); else clear_black();   // cross-fade into the next screen
    boot.render(now_seconds, real_progress, w, h);
    swap();
}
boot.shutdown();
```

The full contract is documented in `src/boot_animation.hpp`. Call `skip()` for a
warm start. GPU memory: about 19 MB at 1080p, 14 MB at 720p (calculated).

## Timeline

| Seconds | What happens |
|---|---|
| 0.25-1.75 | Two lights fly in and draw the swooshes |
| 1.42-2.45 | Letter contours ignite where the lights strike |
| 1.95-2.95 | Chrome fills the letters |
| 2.62 | Impact: accents light up, light shafts, sparks |
| 2.45-4.60 | Light ribbons flow in |
| 4.20 | End of the animation. It shows the VERTEX logo only |

The loading screen is a separate step after that: status text plus a bar driven only by
the `progress` value of the host. When the bar is full, the 0.6 s cross-fade into the
system starts at once. If loading is already complete at 4.20 s, the bar is skipped.

## Tools

- `tools/bake_assets.py <official logo.png> .` regenerates textures and light paths (numpy, scipy, Pillow)
- `demo/render_offline.cpp` renders frames headless on a PC
- `demo/build_switch.sh` builds the standalone `vertex-boot-demo.nro`
- `tests/test_boot.cpp <assets>` checks state contract, resizing, stalls, skip and cross-fade

## Status

Implemented, compiled for Switch, automatically tested on a software renderer.
**Not yet tested on Switch hardware**; the frame rate there is unmeasured. The
demo writes its frame times to `sdmc:/switch/vertex-boot-demo.txt`.

## Third party

stb_image (public domain / MIT), Inter (SIL OFL 1.1, only rasterised text is shipped).
