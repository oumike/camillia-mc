# Camillia for MeshCore v0.1.0-alpha.1

The first release: the Camillia interface on the MeshCore network. This is an
alpha, so expect rough edges.

### Boards
- LilyGo T-Deck Plus, Seeed Wio Tracker L2, Elecrow ThinkNode M9 and Nicolai
  Electronics Tanmatsu.

### What it does
- Channels, direct messages, contacts, repeaters and rooms, working with stock
  MeshCore nodes. 40 channel slots.
- Pairs with the MeshCore phone app over Bluetooth or USB. The Tanmatsu has USB
  only.
- Imports channels and contacts from wadamesh and MeshCore app backups on the SD
  card.
- Settings are grouped behind buttons, one screen per section, with text size
  and nav bar options under Display.
- Tools include a live list of every packet the radio hears.
- Web config: settings, chat and nodes in a browser.
- On the Tanmatsu, Left opens the channel list and Left again locks it beside
  the chat; Right hides it.

### Good to know
- Install over USB, or with bmorcelli's Launcher. After a USB install, later
  versions can update over the air; Launcher installs update through Launcher.
- Installing replaces the firmware on the device.
- Most translations are incomplete, so some text shows in English.
