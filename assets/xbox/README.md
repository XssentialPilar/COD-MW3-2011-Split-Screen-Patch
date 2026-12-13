# Xbox prompts

The 99 SVG files come from [Input Prompts by Kenney](https://opengameart.org/content/input-prompts), released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The originals are in `Xbox Series/Vector` in [the public archive](https://opengameart.org/sites/default/files/kenney_input-prompts_1.zip).

Run `node assets/xbox/build.mjs` with Node 22.2 or later. It generates 99 styled 256 × 256 PNGs under `HD` and the contact sheets `preview.png`, `detail.png`, `runtime.png` and `small.png`. The renderer uses 3 × 3 supersampling, alpha-aware downsampling and a local corner filter. This is offline smoothing, with no full-screen SMAA shader.

The build embeds 24 icons from `buttons.bgra`. Each has four BGRA levels at 128, 64, 32 and 16 pixels. The order is A, B, X, Y, Back, Start, LB, RB, LT, RT, LS, RS, followed by the D-pad, left stick and right stick, each in up, down, left, right order. No additional files are required at runtime.
