# Camillia for MeshCore

Camillia for MeshCore puts the Camillia user interface from
[Camillia for Meshtastic](https://github.com/oumike/camillia-mt) on the
[MeshCore](https://github.com/meshcore-dev/MeshCore) network. MeshCore
networking comes from [meshcomod](https://github.com/ALLFATHER-BV/meshcomod),
so it talks to stock MeshCore nodes, repeaters, room servers and the MeshCore
phone app.

It is a separate firmware from Camillia for Meshtastic. Switching between the
two means reflashing.

## A big thank you to wadamesh

**Thank you to the [wadamesh](https://github.com/ALLFATHER-BV/wadamesh)
project**, the touchscreen firmware for MeshCore, and to everyone who works on
it. wadamesh showed the way: much of Camillia's MeshCore and radio support, and
the radio wiring for many of the boards below, builds on its open source work.
If you like Camillia for MeshCore, go and see
[wadamesh](https://github.com/ALLFATHER-BV/wadamesh) too.

## Boards

- LilyGo T-Deck / T-Deck Plus
- Seeed Wio Tracker L2
- Elecrow ThinkNode M9
- Attaky Mesh Deck 1.0, with the stock LoRa module, the LoRa Pager or the LoRa Pager 1W
- Elecrow CrowPanel Advance 3.5" with the SX1262 module
- LilyGo T-LoRa Pager (SX1262 model)
- LilyGo T-Deck Pro V1.1 (e-paper)
- LilyGo T-Display P4 AMOLED, with the SX1262 or the LR2021 radio, and its clip-on keyboard
- Nicolai Electronics Tanmatsu
- M5Stack CardputerZero with the Cap LoRa-1262: a Linux app from its launcher and a desktop app, not a firmware image

## Using it

See [docs/USE.md](docs/USE.md) for installing, controls, chat, contacts,
settings and the web config. Building from source is in
[docs/BUILD.md](docs/BUILD.md).

## Status

Early development. See `docs/superpowers/specs/` for the design and
`docs/superpowers/plans/` for the implementation plans.

## License

GPL-3.0-or-later. See `LICENSE`.
