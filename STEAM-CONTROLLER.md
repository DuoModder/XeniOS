# 2026 Steam Controller support (iOS)

This branch adds support for the 2026 Valve Steam Controller over Bluetooth LE
(VID:PID `28DE:1303`) to XeniOS on iPhone and iPad.

## Credits

- **XeniOS** by [xenios-jp](https://github.com/xenios-jp/XeniOS) (BSD-3-Clause), the iOS port this branch builds on.
- **Xenia Edge** by [has207](https://github.com/has207/xenia-edge), the base XeniOS is built from.
- **Xenia** by the [Xenia project](https://github.com/xenia-project/xenia), the original Xbox 360 emulator.
- **SteamControllerKit**, the MIT-licensed Swift library already used by the NX2Apple, iCube, ARMSX2, Delta, Provenance, Metaspero, DukeX and Utsuro Steam Controller builds. Its own credits (SDL 3's Triton driver notes, EmuPC protocol research) are in `src/xenia/hid/steam/SteamControllerKit/CREDITS.md`.
- **SDL 3** (zlib), whose virtual-joystick driver presents the pad to XeniOS as a normal gamepad.

## Why not SDL3's own Steam driver

XeniOS pins SDL 3.4.8 (`d9d5536`, May 2026). Its iOS CoreBluetooth HID backend only
knows the `100F6C7A` (report 0x45) input characteristic and labels Triton BLE
reports as 0x42 with a 53-byte size. SDL commit `f6ffa69` (May 28, 2026) later
fixed the report id (0x45) and added the `100F6C7C` (report 0x47) characteristic
used by newer firmware. Rather than bumping SDL under the emulator,
SteamControllerKit, which already handles reports 0x42, 0x45 and 0x47 and is
proven on the iPhone Duo, reads the pad.

## How it works

- `SteamControllerKit` connects to Valve's BLE service, turns off lizard mode and decodes reports.
- `XeniosSteamControllerBridge.swift` forwards samples to `xenios_steam_controller.cc`.
- The C bridge attaches an SDL virtual gamepad (type gamepad, 28DE:1303) while a Steam pad is connected and a game is running, so the existing SDL input driver, button mapping and touch controls keep working unchanged.
- When no game is running, the launcher's controller navigation falls back to the Steam pad if no GameController pad is connected.
- `NSBluetoothAlwaysUsageDescription` is added to `Info_ios.plist`; CoreBluetooth is linked.

Pairing: turn the controller off, hold right bumper + B + Steam for about ten seconds while turning it on, then pair it in iOS Settings > Bluetooth. Allow Bluetooth when XeniOS asks.

Build: the `Steam Controller iOS IPA` workflow builds `XeniOS-SteamController-iOS-ipa` on pushes to `steam-controller`.
