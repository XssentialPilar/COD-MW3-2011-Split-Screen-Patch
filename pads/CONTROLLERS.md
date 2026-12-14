# Controllers and feedback

MW3 Native Split Screen 1.2.0 includes MW3Pads, SDL3, statically linked Opus and the default configuration. The game loads them from `mw3-pads`. Updates keep your `pads.ini`. Use `pads.default.ini` for reference.

## Getting connected

Player 1 can use Xbox and Player 2 can use PlayStation, or the other way around. Two controllers of the same model also work when Windows exposes two distinct devices. The lobby reserves the guest's input slot before loading the level. Reconnect a missing controller before continuing. If a mapper presents both a physical and a virtual copy of the same pad, expose only one of them to the game.

Open Split Screen with the device Player 1 will use. Join with the other controller or press Tab for a keyboard. If Player 1 opened the menu with a pad, Tab gives Player 2 the regular mouse and keyboard. Otherwise it gives Player 2 the dedicated number pad layout. In Survival, press D-pad Up to ready up between waves. Keyboard players use the PC ready binding (normally F5) or number pad divide for shared controls.

| Hardware | Support depends on the features exposed by Windows |
| --- | --- |
| Xbox and XInput | Standard actions, Xbox prompts and vibration on supported devices |
| PS1 or DualShock 2 with an adapter | Buttons and axes. Pressure and vibration depend on the adapter and driver |
| Sixaxis and DualShock 3 | USB or Bluetooth with a compatible driver. Some devices share a model ID. Use the Sixaxis preset for a pad without motors |
| DualShock 4, both revisions | USB, Bluetooth or Sony adapter. Light bar, motion sensors, two touch points and vibration when available |
| DualSense | Motion, touch, microphone button mapping, trigger effects, supported USB haptics and experimental Bluetooth features |
| DualSense Edge | Adds separate rear and Fn buttons when the firmware exposes them |

If a translation layer exposes only a virtual Xbox device, the game shows Xbox prompts and cannot identify the original sensors. If the physical and virtual devices are both visible, use one input path to avoid duplicates. The module leaves system audio defaults, controller pairing, Steam Input and onboard profiles alone.

## Options > Controls

- **P1 sensitivity** and **P2 sensitivity** adjust both look axes independently from 1 to 10. Level 5 is the default. Both levels are saved in `players2/mw3ss_profiles/sticks.cfg`.
- **Vibration** is a shared preference in the Controls section of `pads.ini`. Each device receives its own feedback. Pause and loss of focus stop gameplay feedback.
- **Light bar** uses blue for P1 and amber for P2. Damage shifts the color toward red. At 30 health or below the light pulses red.
- **Adaptive triggers**, **Gyro aiming** and **Touchpad gestures** depend on the hardware reported by Windows. A manual model override alone cannot unlock features requiring physical identification.
- **Haptic feedback** synthesizes two channels from game events. It requires vibration. The driver can fall back to conventional rumble. Turn off haptic feedback if an advanced connection accepts data but produces no sensation.
- **Controller speaker** and **Bluetooth headset** are alternative experimental routes for DualSense and Edge. Both start off. The headset plugs into the controller. Only the game output is duplicated during play. This requires Windows process audio capture on build 20348 or later. The microphone is never recorded.

The [PlayStation prompt index](../assets/playstation/index.json) includes 136 designs. Bound variants follow device and context. Use `[PS:name]` with an index name for other variants.

## Device settings

Settings are read on connection. A full device identifier from your private `pads.log` takes priority over a model section, followed by `[Default]`. The identifier can change with a USB port or transport. Device enumeration order can differ from player order. Do not publish your log.

Example for a second-generation DualShock 4

```ini
[054C:09CC]
Gyro=65
Swipes=1
Vibration=90
```

| Setting | Meaning |
| --- | --- |
| Gyro, Tilt | Range 0–200, initially off. Motion adjusts the camera while L2 is held. Tilt can use the accelerometer if gyro is unavailable |
| Swipes | Set to 1 for one-finger D-pad gestures. Touch click defaults to Share or Create |
| Vibration, Adaptive | Range 0–150 and 0–100 respectively. Defaults are 100 and 75. Zero disables that effect |
| Lights | Set to 0 to suppress the mod's lighting |
| USBHaptics | Set to 1 for rear-channel output on a matched 48 kHz four-channel USB device. The front channels stay silent. Supports 32-bit float or 16-bit PCM |
| BluetoothHaptics | Set to 0 and reconnect to skip the experimental wireless transport |

Assign `RearRight`, `RearLeft`, `FnRight`, `FnLeft`, `TouchClick` and `MicButton` using these values. Use zero to avoid duplicate Edge mappings. MicButton does not change the system mute state.

| Value | Action | Value | Action |
| --- | --- | --- | --- |
| 0 | Disabled | 16 | Start or Options |
| 1, 2, 4, 8 | Up, Down, Left, Right | 32 | Select, Share or Create |
| 64, 128 | L3, R3 | 256, 512 | L1, R1 |
| 4096, 8192 | Cross, Circle | 16384, 32768 | Square, Triangle |

## Build and verification

Run `./pads/build.ps1 -Test` from the source root with PowerShell, tar, CMake, Ninja and LLVM-MinGW x86. The script verifies the [SDL 3.4.22](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) and [Opus 1.6.1](https://downloads.xiph.org/releases/opus/) archives before building. Use `-Sdk`, `-Opus` and `-OutputDir` for local paths.

The virtual tests cover independent effects, hotplug, touch, sensors, watchdogs, USB routing, Bluetooth packet checksums and Opus round trips. Wireless haptics use stereo PCM at 3 kHz and audio uses Opus at 48 kHz. These tests do not establish physical sensation, firmware behavior or audio sync on DualSense and Edge. An older application may need a controller power cycle after enhanced reports.

Technical references include [SDL enhanced reports](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_ENHANCED_REPORTS), [SDL controller tests](https://github.com/libsdl-org/SDL/blob/release-3.4.22/test/testcontroller.c) and [DualSense Haptics](https://github.com/sendement/dualsense-haptics).
