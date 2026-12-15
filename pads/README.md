# Controllers for MW3 Native Split Screen 1.2.5

The [light installer](../README.md#install-or-upgrade) installs MW3Pads, SDL3, the default settings and both prompt sets automatically. Version 1.2.5 keeps the 1.2.0 controller module. The game patch handles the changes to menu navigation and button prompts. The [offline controller guide](CONTROLLERS.md) covers that same runtime.

## Assign the two players

Open **Special Ops → Split Screen** with the device Player 1 wants to use. On the sign-in screen, join with the second device.

| Player 1 | Player 2 presses | Player 2 controls |
| --- | --- | --- |
| Xbox or PlayStation | **A** or **Cross** on a second controller | That controller |
| Keyboard and mouse | **A** or **Cross** | Controller |
| Controller | **Tab** | Keyboard and mouse |
| Keyboard and mouse | **Tab** | Number pad and arrow keys |

Xbox and PlayStation controllers can join in either order. Two identical models work when Windows reports two separate devices. If one controller moves both players, check whether a mapper is exposing the same device twice. A controller presented to Windows as an Xbox device will show Xbox prompts.

## Adjust controls and feedback

In **Options → Controls**, set **P1 sensitivity** and **P2 sensitivity** independently from 1 to 10. Both default to 5. Vibration has one on/off setting, and each device receives feedback from its own player.

Setup preserves an existing `mw3-pads/pads.ini`. Compare it with `pads.default.ini` when checking new settings. Keep `Prompts-HD.zip` packed.

[Device support and troubleshooting](CONTROLLERS.md) · [Keyboard guide](../installer/Guia.txt) · [PlayStation prompts](../assets/playstation/README.md) · [Xbox prompts](../assets/xbox/README.md)
