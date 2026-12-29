### New
- **M5Stack CardputerZero** support, with the Cap LoRa-1262. One package adds two apps: Camillia in the launcher, on the device's own screen and keyboard, and a desktop app with chats, contacts, a node map, tools and settings. Download `camillia-mc-cardputer-zero-v0.4.0_arm64.deb` and install it with `sudo apt install ./camillia-mc-cardputer-zero-v0.4.0_arm64.deb`. This is its first release and it has only been tested in simulation, so expect rough edges.
- CardputerZero: Wi-Fi, GPS, volume, brightness and the clock are the system's own, so Camillia has no settings for them. The web config is on port 18765. It installs beside Camillia for Meshtastic, but only one of them can use the radio at a time.
- **Time zone** setting: pick yours in Settings, Display, or in the web config. Summer time is automatic. It stays on US Eastern until you change it, unless you imported another zone. Not on the CardputerZero, which uses the system's zone.
- **A big thank you to the [wadamesh](https://github.com/ALLFATHER-BV/wadamesh) project**, now in About on the device and in the web config, with a link and QR code. Much of Camillia's MeshCore and radio support builds on its open source work.

### Changed
- **The Camillia flower is now light blue**, on the boot and lock screens, to tell this firmware from Camillia for Meshtastic.
- The name is now written "Camillia for MeshCore" everywhere.

### Fixed
- The Chat button's icon no longer almost disappears when you open a chat while unread messages are flashing it.
