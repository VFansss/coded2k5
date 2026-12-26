# Touch Controls

`coded2k5` uses a single unified FPS touch layout shared between Web and Android (`config/controls.json`). There is no lite/full split.

## Automatic Visibility
- Touch controls are available on both Web and Android.
- When any physical controller input (USB/Bluetooth gamepad, Android handheld buttons, or desktop keyboard) is detected, the touch overlay automatically hides.
- Touching the screen brings the overlay back immediately.

## Gameplay Layout (FPS Mode)
Inspired by modern mobile FPS layouts (CoD Mobile / Quad Touch):

- **Left thumbstick (bottom-left):** Analog movement and strafing.
- **Right screen half (touch-drag):** Direct 1:1 Smooth Aim (updates player yaw and pitch directly every 60 Hz frame, scaled by zoom factor when the visor is active).
- **FIRE (large right-lower button):** Fires the equipped weapon (`R`) and supports **aim-while-firing** (dragging your thumb while holding FIRE continues aiming smoothly).
- **JUMP (`L`), ZOOM (`D-Pad Up`), RELOAD (`D-Pad Down`):** Clustered around the right thumb for quick reach.
- **W- / W+ (`D-Pad Left` / `Right`):** Cycle weapons.
- **MAP (`SELECT`) & PAUSE (`START`):** Top center, out of the way of accidental touches.

## Menu Layout (Title, Terminal, Pause, Map)
When the game is not in active FPS control (detected via `coded_arms_player_in_control()`), the overlay switches automatically to a clean PSP menu pad (D-pad, Cross/Circle/Square/Triangle, L/R, Start/Select).
