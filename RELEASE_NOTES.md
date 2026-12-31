### New
- **Quick settings, a pull-down panel on every board.** Swipe down from the top edge for your node name, the clock and date, and five tiles that switch settings from any screen. Tap a tile to switch it; hold it, or press R, to replace it with another. It starts with Wi-Fi, Bluetooth, GPS, Web config and Global channel, and a board without one of those gets a different tile.
- Keys for Quick settings: Alt+Q on the T-Deck, Mesh Deck and Tanmatsu, the purple diamond key on the Tanmatsu, F6 on the T-Display P4 keyboard, Symbol+Space on the T-LoRa Pager, the Map button on the M9, and 6 on the CardputerZero. It is also in Tools on the Pager and M9.
- **The keyboard light can turn itself off.** Settings has a new Keyboard section with Light timeout and Brightness, on the T-Deck, T-Deck Pro, T-LoRa Pager (timeout only) and T-Display P4 with its keyboard. It is in the web config too.
- **The unread keyboard blink can stop by itself.** Blink timeout is in Sound & Alerts, on the T-Deck, T-Deck Pro and T-LoRa Pager. Both timeouts start at Never.

### Changed
- **M9:** the Map button opens Quick settings instead of Contacts. Press N for Contacts.
- **Tanmatsu and T-Display P4 keyboard:** the sixth function key opens Quick settings instead of Help. Press P for Help, or F10 on the P4.
- Sound is now called Sound & Alerts.
- **Going back to v0.5.0 or older resets your display, sound and Wi-Fi settings.** Export them first if you might. Updating keeps them.

### Fixed
- **Every setting is now in the settings export and import,** including the keyboard light switch and the T-Display P4's antenna. An import that would switch to the external antenna first asks whether one is attached. Your private key is still only included if you tick it.
- **Chat history keeps saving when Camillia is installed with bmorcelli's Launcher.** Launcher leaves less room for it, so when it does not all fit, the oldest messages of the longest conversations are left out.
- T-Deck Pro: the unread keyboard blink can be turned off, and a keyboard light turned off with Alt+B stays off after a restart or an unlock.
