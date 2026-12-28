### New
- **Global channel:** a public chat room over the internet, shared with people on Camillia for Meshtastic. It is at the top of the channel list and in the web chat, and never uses the radio. **It is on by default: once your device is on Wi-Fi with internet, its node name is announced on a public server.** To turn it off, go to Settings, Connections, Global channel.
- Global is not private. Anyone can read it or pose as someone else. Your location is never sent there, and there are no direct messages over it.
- **Chat style:** pick Classic, Bubbles, Outline or IRC in Settings, Display, or in the web config.
- **Attaky Mesh Deck** support, with the stock LoRa module, the LoRa Pager or the LoRa Pager 1W. For the first install, flash the factory image over USB, then turn the device off and on.
- Mesh Deck with a LoRa Pager: microSD card, buzzer and vibration motor support. A message at boot tells you if a microSD card is blocking the radio.
- **Pager 1W owners:** set Settings, Radio & Identity, LoRa module to LoRa Pager 1W. Until you do, the device transmits about 8 dB more than the screen shows. The 1W output figures are estimates.
- Settings files now include the Global switch, the chat style, vibration, and the Mesh Deck's Pager settings.

### Fixed
- Wio Tracker L2: the highlight in the emoji and symbols pop-ups no longer stays on the close button.
- Up and Down on a D-pad now move a whole row in the emoji and symbols pop-ups.

### Known issue
- Incoming messages do not play a sound, vibrate or blink the keyboard light yet, on any board. The Sound and Vibration settings only play previews.

Pull request: #5
