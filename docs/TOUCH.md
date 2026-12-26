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
- **JUMP (`L`), W+ (`D-Pad Right`), ZOOM (`D-Pad Up`), RELOAD (`D-Pad Down`):** Arranged in an ergonomic radial arc around `FIRE` for quick thumb reach.
- **W- (`D-Pad Left`):** Placed near the left thumbstick so weapon cycling works smoothly with two thumbs.
- **X (Contagion only):** Shown in FPS gameplay mode in *Coded Arms: Contagion* for tutorial dialogue skip and interaction.
- **SELECT & START:** Top center in landscape, bottom center in portrait, out of the way of accidental touches.

## Portrait Orientation
- When the screen is taller than it is wide (`h > w`), the touch overlay switches automatically to a dedicated portrait layout that scales proportionally to screen width and places all FPS and menu controls cleanly in the lower black area beneath the 16:9 game viewport with zero overlap.
- In portrait FPS mode, dragging anywhere on the game viewport or right half smoothly controls 1:1 aiming while the lower-left area operates the movement stick.

## Menu Layout (Title, Terminal, Pause, Map)
When the game is not in active FPS control, the overlay switches automatically to a clean PSP menu pad (D-pad, Cross/Circle/Square/Triangle, L/R, Start/Select, plus a compact analog stick for rotating the 3D map).
