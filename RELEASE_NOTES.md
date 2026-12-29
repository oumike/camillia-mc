### New
- **Elecrow CrowPanel Advance 3.5"** support, with the SX1262 LoRa module. It is touch only, with an on-screen keyboard. There is no sound or battery reading. For the first install, flash the factory image over USB.
- **LilyGo T-LoRa Pager** support, for the SX1262 model only. The channel list stays beside the chat: turn the wheel to switch channels, and click it to move onto the messages. For the first install, flash the factory image over USB.
- **Screen orientation** on the Wio Tracker L2 and CrowPanel 3.5": choose landscape or portrait, either way up, in Settings, Display, or in the web config. The device restarts to apply it.
- **Set up channels in the web config:** add, edit and delete Public, Hashtag and Private channels under Config, Channels. Saved keys are never shown in the browser.
- **Pick your manual position on a map** in the web config, under Config, Location. Your browser needs internet access for the map.
- **Startup sound** can be turned off in Settings, Sound, or in the web config.

### Changed
- **Direct messages are now in the channel list**, below the channels, and open like a channel. The separate Direct Messages screen, its button and its D and Alt+D shortcuts are gone. To start a conversation, select a contact and press D. Your stored messages are kept.
- **Repeaters have their own full-screen page**, with the console and the status as separate views. They are no longer listed as direct messages.
- Channels has its own button in Settings, and the phone app section is now called Companion.
- The device restarts after importing settings, and after a theme change in the web config. Web config is off after a restart, so turn it on again on the device.
- Exporting settings: the private key choice is now the first row. It is still off every time.
- Tanmatsu: the coloured keys now open Home, Chat, Contacts, Tools, Settings and Help, in that order.
- M9: the button below Home now opens Settings.

### Fixed
- Private channel keys can be entered as hex, the way the MeshCore apps show them, as well as base64.
- The web config's node map tries again after a failed load instead of staying blank.
- Importing settings now restores Keyboard blink on boards without a vibration motor.
