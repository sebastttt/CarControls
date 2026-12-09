# CarControls

Brings GTA V PC driving controls plus quick keyboard shortcuts for GTA VI-specific vehicle features to **GTA VI (Xbox Series build `1.0.2.1`)**.

Active only while seated in the **driver seat of cars, motorcycles, and boats** (`!is_aircraft`), while gameplay is focused and unpaused. On-foot, passengers, and aircraft remain untouched. Always active while driving (no toggle hotkey).

## Controls

### GTA V PC Driving Controls

| Key / Mouse | Action | Controller Mapping |
| :--- | :--- | :--- |
| **`W`** / **`S`** | Throttle (`RT`) / Brake & Reverse (`LT`) | Triggers (`RT` / `LT`, decoupled from `LMB`/`RMB`) |
| **`A`** / **`D`** | Steer Left / Right | Left Stick `X` |
| **`Left Shift`** / **`Left Ctrl`** | Lean Forward / Lean Back & Wheelie | Left Stick `Y` |
| **`Space`** *(or **`Enter`**)* | Handbrake | `A` |
| **`E`** | Horn / Siren / Nitro | `LS` (Left Stick Click) |
| **`X`** *(hold)* | Duck Behind Wheel | `B` (hold) |
| **`H`** *(tap)* | Toggle Headlights / High Beams | `B` (`95 ms` edge pulse so holding `H` does not duck) |
| **`Left Mouse`** | Drive-By Fire | `RB` (only when mouse captured & radial wheel closed) |
| **`Right Mouse`** / **`Tab`** | Drive-By Aim / Weapon | `LB` |
| **`R`** *(hold)* / **`Down Arrow`** | Cinematic Camera | `D-Pad Down` |
| **`F`** | Exit Vehicle | `Y` |
| **`C`** / **`Middle Mouse`** | Look Behind | `RS` (preserved via launcher bindings) |

*(Pairs with [CameraViewCycle](https://github.com/sebastttt/CameraViewCycle) for **`V`** camera distance cycling and [NoVehicleAutoCenter](https://github.com/sebastttt/NoVehicleAutoCenter) for a free 360-degree driving mouse camera.)*

### Extra GTA VI Vehicle Shortcuts

| Key | Action | Implementation |
| :--- | :--- | :--- |
| **`K`** *(hold)* | **Vehicle Controls Menu** (windows, trunk, hood, hazards, interior light) | Holds `D-Pad Left` + injects Right Stick `UP` during `260..460 ms`; browse with `A`/`D` and toggle with `Space` |
| **`T`** *(tap)* | **Exit Vehicle (Engine, Lights & Radio ON)** | `240 ms` double-tap macro on `Y` (stays alive as ped steps out) |
| **`Z`** / **`B`** *(tap)* | Left / Right Turn Signal | `95 ms` pulse on `D-Pad Left` / `D-Pad Right` |
| **`N`** *(tap)* | Radio ON / OFF Toggle | `225 ms` double-tap macro on `D-Pad Left` |
| **`Q`** *(hold)* | Radio / Vehicle Wheel | Holds `D-Pad Left` (suppresses `Q` -> `RB` bleed from default bindings) |
| **`.`** / **`,`** *(tap)* | Next / Cycle Radio Station | `95 ms` pulse on `D-Pad Left` |
| **`G`** | Door Bash / Bike Kick | `X` |
| **`U`** *(hold)* / **`Up Arrow`** | In-Vehicle Context Interaction | `D-Pad Up` |

## Requirements

- **Game:** GTA VI Xbox Series build `1.0.2.1` (`TimeDateStamp = 0x6AF783D4`, `SizeOfImage = 0x0B06D000`)
- **Loader:** [`larpcity/larp`](https://github.com/larpcity/larp) with `ViceHook.dll`
- **OS:** Windows 10 / 11 (x64)

## Installation

1. Download `CarControls.asi` from Releases or build it from source.
2. Copy `CarControls.asi` into `<GTA6_Launcher>\mods\`.
3. Launch the game through the launcher.

### Uninstall

Delete `CarControls.asi` (and optionally `CarControls.log`) from `<GTA6_Launcher>\mods\`.

## Building from Source

Requires LLVM/Clang for Windows x64 (for example MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-clang`):

```powershell
# PowerShell build script (outputs dist\CarControls.asi)
./build.ps1
```

Or with `make` / `clang` directly:

```bash
make
# or:
clang -shared -O2 -Wall -Wextra -Werror -o dist/CarControls.asi src/CarControls.c -lpsapi -luser32
```

## Troubleshooting

- Check `<GTA6_Launcher>\mods\CarControls.log` after launching the game.
- Expected log entries:
  - `hook installed: GTA V car controls + GTA VI vehicle shortcuts ON (always active)`
  - `entered surface vehicle driver seat: GTA V car controls active`
- If drive-by shooting stops working while clicking menus, ensure the game window is focused and mouse capture is active (`F5`/`F10` overlays closed).

## Compatibility

- **Multiplayer:** Singleplayer / offline only.
- **Conflicts:** Hooks `RVA 0x007A4671` -> `0x001FEC90` (`ioPad::SetLeftStick` inside `ioPad::Update`). Fully compatible with `FlightControls` (which hooks `RVA 0x007A4255` and applies only to aircraft pilots), `NoVehicleAutoCenter`, `CameraViewCycle`, and `NoVignette`.

## Credits & AI Disclosure

- **Credits:** Based on the GTA VI build `1.0.2.1` GameInput/ioPad/ECS/HUD/seat research and `ViceHook.dll` from [`Darner / larpcity/larp`](https://github.com/larpcity/larp) (`GPL-3.0`).
- **AI Disclosure:** Developed with the assistance of Google Antigravity (AI coding assistant).

## License

Licensed under the [GNU General Public License v3.0](./LICENSE).
