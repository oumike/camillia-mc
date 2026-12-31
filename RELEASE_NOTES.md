### New
- **LilyGo T-Deck Pro** support (V1.1 hardware only), with the screens redrawn for its black-and-white e-paper. Long lists have a scrollbar and up/down buttons, so nothing needs dragging. Flash it over USB the first time.
- **LilyGo T-Display P4 AMOLED** support. There are two images, SX1262 and LR2021: pick the one for the radio in yours, and flash it over USB the first time. The LR2021 image has not been tested on hardware. Wi-Fi needs ESP-Hosted v2.12.13 on the board's ESP32-C6; the release includes that image and a script to write it.
- T-Display P4: **switch between the internal and an external LoRa antenna** in Settings, Radio & Identity, or in the web config. Attach the external antenna before you switch: transmitting without one can damage the radio.
- T-Display P4: works upright or in landscape. Attaching the clip-on keyboard while upright restarts it in landscape after ten seconds, unless you cancel. F1 to F5 and F10 open the screens, F7 switches the keyboard light and F11 sets its brightness.

### Changed
- **New lock screen on every board:** the node name, time and date are in the middle, with LOCKED and how to unlock that device below them. Unread messages are along the bottom; smaller screens show fewer of them than before.
- **The contact info page shows every keyboard shortcut** that works on that contact: message, path, reset path, favourite, locate, telemetry, delete, and log in for repeaters and room servers. On boards without a touchscreen, the Actions and Back buttons are gone to make room; Enter still opens the actions menu.

### Fixed
- **Exporting and importing settings now includes your channels and contacts.** They were never in the file, so an import could not restore them. **Export again after updating:** files from older versions hold neither. Contacts keep their favourite mark and telemetry permissions; messages are not in the file. v0.4.0 and older cannot read a file over 4 KB, which a contact list soon passes. The file now has your channel keys in plain text, as it already did your Wi-Fi password, so keep it private.
- Exports also now include the nav bar and its alignment, the channel panel lock, the firmware update options, all your saved Wi-Fi networks and the AP choice.
- **The map now works from the keyboard.** Its keys did nothing before: the arrows or i/j/k/l move it, m and n zoom, and Enter, Backspace or Esc closes it and takes you back to where you were.
- CardputerZero: the emoji picker no longer shows empty boxes.
- Long values in Settings stay on one line.
