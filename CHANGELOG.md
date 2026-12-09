# Changelog

All notable changes to `CarControls` are documented in this file.

## [1.0.0] - 2026-12-08

### Added
- Initial release for GTA VI Xbox Series build `1.0.2.1` (`0x6AF783D4`).
- Call-site hook on `ioPad::SetLeftStick` (`RVA 0x007A4671` -> `0x001FEC90`) inside `ioPad::Update` using verified build `1.0.2.1` ECS/seat/HUD state detection.
- GTA V PC car/bike/boat controls plus GTA VI shortcuts (`K` Vehicle Controls Menu, `T` engine-on exit, `Z`/`B` turn signals, `N` radio toggle, `Q` radio wheel, `.`/`,` station cycle, `G` door bash/bike kick, `U` context interaction).
- Always-active behavior while driving surface vehicles without a toggle hotkey.
