# PlayStation prompts

The 136 designs are based on [Kenney Input Prompts 1.5A](https://kenney.nl/assets/input-prompts). See the [CC0 notice](License.txt). The HD catalog contains transparent 512 × 512 PNGs and a [contact sheet](preview.png).

At sign-in, use Cross to join, Circle to leave, Square for profiles and Triangle for storage. Prompts follow the player navigating a shared menu. Pause keeps its original owner.

| Detected controller | Summary | Pause |
| --- | --- | --- |
| DualShock 3 | Select | Start |
| DualShock 4 | Share | Options |
| DualSense or Edge | Create | Options |

A virtual Xbox device receives Xbox prompts. An unidentified Sony controller uses the DualShock 4 layout. Each device is evaluated independently.

## Source build

The repository includes the original SVGs in `Vector/`. Run `node assets/playstation/build.mjs` from the root with Node 22.2 or later to regenerate the atlas. Both controller families use `assets/prompt_raster.mjs`.

[index.json](index.json) gives the order in `buttons.bgra`. The first 24 controls and four PS4 and PS5 center buttons have 128, 64, 32 and 16 pixel levels. Other designs have 64, 32 and 16 pixel levels. The game creates a texture on first use. Short labels keep the center buttons legible at 16 pixels.
