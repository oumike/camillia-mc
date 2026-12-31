# Using Camillia for MeshCore

This guide covers day-to-day use of Camillia for MeshCore on the LilyGo T-Deck
Plus: installing it, finding your way around, chatting on channels and in
direct messages, working with contacts, repeaters and room servers, and every
setting. For building from source, see [BUILD.md](BUILD.md). For board wiring,
see [HARDWARE.md](HARDWARE.md).

Camillia for MeshCore speaks stock MeshCore. It talks to other MeshCore
handhelds, repeaters and room servers, and the MeshCore phone app can use it as
a companion radio. It does not talk to Meshtastic nodes; that is a different
firmware, [Camillia for Meshtastic](https://github.com/oumike/camillia-mt).

## Contents

- [Installing](#installing)
- [First boot and your identity](#first-boot-and-your-identity)
- [Controls](#controls)
- [Home](#home)
- [Chat and channels](#chat-and-channels)
- [Global](#global)
- [Writing a message](#writing-a-message)
- [Message marks and repeats heard](#message-marks-and-repeats-heard)
- [Direct messages](#direct-messages)
- [Contacts](#contacts)
- [Maps and location](#maps-and-location)
- [Repeaters and room servers](#repeaters-and-room-servers)
- [Tools](#tools)
- [Settings](#settings)
- [Web config](#web-config)
- [Using the MeshCore phone app](#using-the-meshcore-phone-app)
- [Exporting and importing settings](#exporting-and-importing-settings)
- [Factory reset](#factory-reset)
- [Help and system stats](#help-and-system-stats)
- [Troubleshooting](#troubleshooting)

## Installing

Each release publishes, per board:

| File | What it is for |
| --- | --- |
| `camillia-mc-tdeck-v<version>.bin` | Full (merged) image, written at address 0x0. Use it with the web flasher, bmorcelli's Launcher or `flash.sh`. |
| `camillia-mc-tdeck-v<version>-ota.bin` and `.sig` | Signed app image that the device downloads itself for over-the-air updates. You don't need to handle these. |
| `flash.sh` | USB flashing helper. |

Installing Camillia for MeshCore replaces whatever firmware was on the device,
including Camillia for Meshtastic. Going back means reflashing that one.

### Web flasher

Open [camillia.sumat.org/mc/](https://camillia.sumat.org/mc/) in a desktop
browser that supports Web Serial (Chrome or Edge), connect the T-Deck Plus over
USB, and follow the page.

### bmorcelli's Launcher

Copy the full image, `camillia-mc-tdeck-v<version>.bin` (not the `-ota.bin`), to
the SD card and install it from Launcher. A firmware installed by Launcher
cannot update itself over the air, because the other app slot belongs to
Launcher. Install new versions through Launcher the same way.

Use the full image: it is the one that makes Launcher create the storage
Camillia keeps channels, contacts and messages in. With the `-ota.bin` they are
lost at every restart. Launcher's storage is smaller than a USB install's, so
after a restart long conversations keep fewer of their older messages.

### flash.sh over USB

With `esptool.py` installed and the full image in the same directory:

```
./flash.sh camillia-mc-tdeck-v<version>.bin [port]
./flash.sh tdeck [port]          # picks camillia-mc-tdeck-v*.bin from this directory
```

The default port is `/dev/ttyUSB0`; on macOS use `/dev/cu.usbmodem*`. A plain
flash keeps your settings and node identity. `--erase` (`-E`) wipes the whole
chip first, which gives the device a new identity; other nodes then no longer
recognize it. Use erase only when you mean to start over.

### Over-the-air updates

A device installed from the full image (web flasher or `flash.sh`) can update
itself from **Settings → Firmware Update**. It needs a Wi-Fi network connection.
See [Firmware Update](#firmware-update) for the rows. Every downloaded image is
checked against a signing key built into the firmware before it is installed,
and the device refuses an image older than the one it runs.

### Building it yourself

See [BUILD.md](BUILD.md).

## First boot and your identity

On first boot the device creates a new MeshCore identity (a public/private key
pair). It stores it on its own flash file system, with a second copy kept in
case the first is lost. Flashing a new version keeps it; only an erase flash or
a [factory reset](#factory-reset) replaces it.

The first start after an erase or a factory reset walks you through setup:

1. **Restore your latest backup?** appears when a settings file is found, with
   its name and date. You can also choose another file. A restore restarts the
   device and ends the setup.
2. **Name this device.** Leave it empty to keep the default name.
3. **Radio settings.** Pick your region's preset, or **Other** to set them by
   hand in Settings later. They must match your mesh.
4. On a Mesh Deck with a LoRa Pager, which one it is.
5. A summary, where you can change the name or the radio settings.

**Skip setup** is in every step's menu and keeps what is set so far. Going back
returns to the step before. If the power goes before the end, it asks again.

- **Node name:** defaults to the first four bytes of your public key as eight
  hex characters, for example `3FA8C210`. Change it in **Settings → Radio & Identity → Node name**.
- **Channels:** you start with one channel, **Public**, the standard MeshCore
  public channel.
- **Radio:** the default is 869.618 MHz, 62.5 kHz bandwidth, spreading factor 8,
  coding rate 4/5, 22 dBm. No preset matches this exactly, so **Preset** reads
  **Custom**. Set the radio to match your local mesh before anything else (see
  [Radio & Identity](#radio--identity)).

Other nodes learn about you from your *adverts*. Send one from Home, from
Channel Actions (**A**) or from **Settings → Radio & Identity → Send advert** once your radio is set.

## Controls

You can drive everything from the keyboard and trackball. The touch screen
works too: tap rows and buttons, and use the nav bar at the bottom.

### Keyboard and trackball

- **Trackball roll:** moves the selection (up, down, left, right).
- **Trackball click:** same as Enter.
- **Enter:** opens, picks or confirms.
- **Backspace** (shown on screen as **Bksp**): goes back or closes. **Esc** also
  works where your keyboard sends it.
- **j / k:** move down / up, like the trackball, in lists that use them.

### Global shortcuts

These work from the main screens (not while you are typing in a text box):

| Key | Opens |
| --- | --- |
| **H** | Home |
| **C** | Chat (on the chat screen, opens the channel list) |
| **N** | Contacts |
| **A** | Channel Actions |
| **L** | Tools |
| **F** | Settings |
| **P** | Help |
| **Space** | Write a message in the current channel (on the chat screen) |
| **E** | Emoji picker, sending one emoji to the current channel (on the chat screen) |

**Alt** chords do the same from anywhere, including from inside other screens:
**Alt+H** Home, **Alt+C** Chat, **Alt+N** Contacts,
**Alt+L** Tools, **Alt+F** Settings, **Alt+P** Help, **Alt+Q**
[Quick settings](#quick-settings), and **Alt+Backspace** Back.
Alt chords need T-Deck keyboard firmware that reports raw key presses; with the
stock keyboard firmware, use the plain letters.

### Touch and the nav bar

The bar along the bottom has, left to right: **Home**, **Chat**,
**Contacts**, **Tools**, **Settings** and **?** (Help). **Chat** blinks while
there are unread messages, on a channel or direct. The bar also shows small
status icons for GPS and Wi-Fi.

**Settings → Display** can hide the bar on boards with a keyboard, or move it to
the left or right edge. On the Tanmatsu each button also shows the shape printed
on the coloured function key that opens it.

Boards with function keys or buttons:

| Board | Keys |
| --- | --- |
| **Tanmatsu** | The six coloured keys follow the bar: Home, Chat, Contacts, Tools, Settings, then [Quick settings](#quick-settings). **P** opens Help |
| **M9** | **Home** Home, **Messages** Chat, the button below Home Settings, **Map** [Quick settings](#quick-settings), the button below Back Tools. **N** opens Contacts |

On the Tanmatsu, the channel list can stay beside the chat. From the chat,
**Left** moves into the list: Up/Down choose, **Enter** switches and **Right**
goes back. **Right** from the chat hides the list. While it is hidden, **Left**
opens it over the chat, and **Left** again locks it in place. **Settings →
Display → Channel panel** does the same.

On the chat screen, swipe in from the left edge to open the channel list, and
swipe left to close it. Tap a message to select it.

### On the Wio Tracker L2

The Wio Tracker L2 has no keyboard, so everything is done by touch.

- **Typing:** an on-screen keyboard opens whenever there is text to enter:
  writing a message, a channel name or key, or a text setting.
- **Getting around:** use the nav bar at the bottom. Screens that take letter
  keys on the T-Deck have buttons for them on the Wio, under the title (for
  example **Map** and **GPS** on Contacts, and **Command**, **Status**,
  **Neighbours** and **Log in** on the repeater screen). Menus and the map
  close with the **X** in their top-right corner.
- **Wake button:** touch does not wake the screen. Tap the Wake button to turn
  the screen off, or, when it is dark, to show the lock screen. Hold it to wake
  the screen or unlock it.

### On the CrowPanel 3.5"

Like the Wio Tracker L2, it is used entirely by touch, with the same on-screen
keyboard and buttons. It has no wake button: tap the screen to wake or unlock
it. There is no battery reading and no sound. Held upright (**Settings → Display →
Screen orientation**), its nav bar is taller and the keyboard sits at the bottom
with the chat in view above it.

### On the T-LoRa Pager

There is no touch screen: the wheel and the keyboard do everything.

- **Wheel:** turn it to move through lists, menus and buttons, and click it to
  open or choose.
- **Chat:** the channel list, with your direct messages, stays beside the chat.
  Turning the wheel switches between them. Click it to move onto the messages,
  where turning goes from one to the next, and click again to leave. **Enter** or
  **Space** replies to the highlighted message.
- **Writing:** the wheel moves the text cursor. Turn it past the end of the text
  to reach the emoji button, then click.
- **Map:** the wheel moves it up and down. **I**, **J**, **K** and **L** move it
  every way; **M** and **N** zoom.
- **Symbol+Backspace** goes to Home from anywhere. The Pager has no Alt key, so
  use the plain letters in [Global shortcuts](#global-shortcuts).
- **BOOT** is the screen button: tap it to put the screen away or show the lock
  screen. Click the wheel or press any key to unlock, or hold BOOT.

### On the T-Deck Pro

The screen is black-and-white e-paper, so Camillia draws it differently: no
themes, colours or animation. The selected item has a thick border, unread
messages show as a thick ring round the Chat button, and maps are shaded with
dots. Touch and the keyboard both work, with the keys in
[Global shortcuts](#global-shortcuts); there is no trackball.

- **Moving:** **J** and **K** go up and down. **Alt+E** and **Alt+X** do the same
  while typing too, and **Alt+S** and **Alt+F** go left and right. Alt+F is
  therefore not Settings here: press **F** by itself. **Alt+Q** is Esc.
- **Screen off:** hold **BOOT**, or hold **Space** when you are not typing. The
  panel keeps showing the lock screen, updated once a minute and when messages
  arrive.
  Hold either again to come back; other keys and touch do nothing until then.
- **Keyboard light:** **Alt+B**.
- **Scrolling:** a list too long for the screen has a scrollbar and two arrow
  buttons at its right edge. Tap an arrow to move a screenful; dragging works too,
  but is slow on e-paper.
- **Emoji:** use **Page Up** and **Page Down** under the list rather than
  dragging it.
- **Tools:** the graphs use a solid and a dashed line where other boards use two
  colours.

### On the T-Display P4

It is used by touch, held upright, with the same on-screen keyboard and buttons
as the Wio Tracker L2. Upright, GPS, Wi-Fi and the battery are in a strip under
the nav bar. **Settings → Display → Screen orientation** turns it.

- **BOOT button:** tap it to turn the screen off, or, when it is dark, to show
  the lock screen. Hold it to wake or unlock. Touching the screen also wakes and
  unlocks it.
- **Antenna:** choose the internal antenna or the external socket in **Settings →
  Radio & Identity → Antenna**. See [below](#t-display-p4-antenna).

**The clip-on keyboard** can go on or come off at any time:

- Attached while upright, it counts down ten seconds and restarts in landscape.
  **Reboot now** or Enter skips the wait; **Cancel** or Esc stays upright. It asks
  once each time the keyboard is attached. Taking it off changes nothing.
- The on-screen keyboard stays away while it is on.
- **F1** Home, **F2** Chat, **F3** Contacts, **F4** Tools, **F5** Settings, **F6**
  Quick settings, **F10** Help. In landscape the nav bar shows them beside the icons.
- **F7** turns the keyboard light on or off; **F11** steps its brightness.

### On the Tanmatsu

The lowest button on the right side is the screen button: tap it to put the
screen away or show the lock screen, and hold it to unlock.

### On the CardputerZero

The CardputerZero runs Camillia as an app. Install the `.deb` from the release
with `sudo apt install ./camillia-mc-cardputer-zero-<version>_arm64.deb`, then
start **Camillia for MeshCore** from the launcher; it uses the keyboard as the
T-Deck does. Close other apps that use the LoRa cap first, Camillia for
Meshtastic included.

Wi-Fi, GPS, volume, brightness, the screen timeout and the clock are the
system's: set them in the launcher's Settings app. Camillia has no rows for
them, nor for firmware updates. The web config is on port **18765**.

On the Raspberry Pi desktop, **Camillia for MeshCore** is under **Radio** in the
menu once it has been started from the launcher; to add it without starting it,
run `/usr/share/APPLaunch/bin/camillia-mc-launch --menu`. That is a desktop app of its own, on the same
messages, contacts and settings:

- **Home**, **Chats** and **Contacts** are in the header bar, or **Ctrl+1**,
  **Ctrl+2** and **Ctrl+3**. **Ctrl+Q** quits.
- Double-click a contact to message it, or to log in to a repeater or room
  server, which opens in a window of its own.
- The menu sends adverts and opens **Live**, **Signal**, **Channel Use**,
  **Discovery**, **Node Map** and **Preferences** (**Ctrl+comma**), where the
  channels are too.
- New messages show as desktop notifications while the window is in the
  background.

Only one of the two runs at a time.

### Screen timeout and the lock screen

After the screen timeout (**Settings → Display → Screen timeout**, default 30 s) the
backlight dims, then the lock screen appears. It shows your node name, the clock and
date, **LOCKED** and how to unlock this device, with the battery in the corner. Unread
messages are previewed along the bottom, as many as fit. After five more minutes
the panel turns off.

- **Wake the screen** or leave the lock screen with a **trackball click**. Keys,
  rolling the trackball and touch do not wake it. The waking click does nothing
  else, so it can't send or open anything by accident.
- **Turn the screen off now:** hold the trackball click for 2 seconds.

The radio keeps receiving while the screen is off.

### Quick settings

Quick settings is a panel with your node name, the clock and date, and five tiles
that switch a setting without opening Settings. A lit tile is on. It opens over
whatever is on screen.

| Board | Opens and closes it |
| --- | --- |
| **Any touch screen** | Swipe down from the very top edge; swipe up, or tap below the panel, to close |
| **T-Deck, Mesh Deck, Tanmatsu** | **Alt+Q** |
| **Tanmatsu** | The purple diamond key |
| **T-Display P4 keyboard** | **F6** |
| **T-LoRa Pager** | **Symbol+Space**, or **Q** in Tools |
| **M9** | The **Map** button, or **Q** in Tools |
| **CardputerZero** | **6** |

- **Switch a tile:** tap it, or move to it and press **Enter**. Anything the setting
  asks in Settings, it asks here too.
- **Replace a tile:** hold it, or move to it and press **R**, and pick from the list.
- **Bksp** goes back or closes.

The tiles start as Wi-Fi, Bluetooth, GPS, Web config and Global channel. The others
are Share location, Send advert, Mute alerts, Startup sound, Keyboard blink, Keyboard
light, Nav bar, Channel panel, RX boosted gain, Client repeat, Overwrite oldest, USB
companion, Check on boot and High power. Only those your board has are offered, and
one it lacks is replaced. A faded tile cannot be switched right now. Your tiles are
part of exported settings.

## Home

Home is the dashboard. The top shows the clock, date, battery and your node
name. Below are three cards:

| Card | Shows | Enter or tap |
| --- | --- | --- |
| **Messages** | Unread count (**unread**) or **No new messages** | Opens the chat |
| **Contacts** | How many contacts you know (**known**) | Opens Contacts |
| **Advert** | When you last advertised (**just now**, **5m ago**, ...) | Sends a zero-hop advert |

On the **Advert** card, **F** or a long press sends a *flood* advert instead
(the card hints **Hold: flood**). After sending, the card shows **Zero-hop**,
**Flood** or **Failed**.

- A **zero-hop** advert reaches only nodes in direct radio range.
- A **flood** advert is passed on by repeaters to the whole mesh.

With no card selected, **Down** or **Right** selects **Messages** and **Left**
selects **Advert**.

## Chat and channels

The chat screen shows one channel at a time, with the channel name in the
header. Messages from others read `HH:MM [Name] text`; yours read
`HH:MM <me> text`. That is the **Classic** style; **Settings → Display → Chat
style** also has **Bubbles**, **Outline** and **IRC**. Dividers such as "June 24th 2026" separate days. A channel
with unread messages pulses in the channel list.

**Switching channels:** press **C** on the chat screen, tap the channel name in
the header, or swipe in from the left edge. Move with the trackball and press
Enter.

**Moving through messages:** roll the trackball up or down (or **j**/**k**) to
put a cursor on a message and move it. **Backspace** removes the cursor.

**Replying:** with someone else's message selected, press **Enter** or
**Space** (or tap the selected message again). The reply opens with
`@[name] ` already filled in.

If you have no channels, the chat says **No channels. Press A to add one.**

### Channel Actions

Press **A** for **Channel Actions**:

- **(E)dit channel:** edit the channel you are reading.
- **(M)anage channels:** the list of all channel slots.
- **(T)urn off Global:** replaces Edit while you are reading [Global](#global).
- **(S)end advert:** **(Z)ero-hop** or **(F)lood**. You see **Zero-hop advert
  sent.**, **Flood advert sent.** or **Advert could not be sent.**

### Adding and editing channels

**(M)anage channels** shows 40 slots, empty ones as
`N  (empty)`. Pick a slot
with the trackball and press Enter to edit it. The same list is in **Settings →
Channels**.

The channel editor has these rows:

| Row | What it does |
| --- | --- |
| **Name** | The channel name. |
| **Type** | Cycles **Public**, **Hashtag**, **Private**. |
| **Key** | Shows **default** for Public, **from name** for Hashtag, or **AES-128**/**AES-256** for Private. On a Private channel, Enter lets you type or paste a key. |
| **Generate key** | Private only: makes a new random 128-bit key. |
| **Save** | Saves the channel. |
| **Delete** | Deletes the channel. |

The three types:

- **Public:** the standard MeshCore public channel, with the well-known key that
  every MeshCore device uses.
- **Hashtag:** a named channel like `#local`, whose key is made from its name.
  Anyone who joins the same hashtag name hears it. Picking Hashtag puts `#` in
  front of the name for you.
- **Private:** a channel with its own secret key. Everyone on it needs the same
  name and key. Type the key as hex (as the MeshCore app shows it) or base64, of
  16 or 32 bytes. The T-Deck keyboard has
  no `=` key, so the key editor has an on-screen **=** button for base64
  padding.

To join an existing private channel, create it with the same name and paste
in its key. To start one, use **Generate key**, then share the key (shown on the
**Key** row's editor) with the others.

Notes:

- Saving a channel that changed clears that slot's message history.
- The last channel can't be deleted (**The last channel cannot be deleted.**).
- Errors you may see: **A hashtag channel needs a name.**, **A private channel
  needs a name.**, **The key must be 16 or 32 bytes.**, **The name is too
  long.**

## Global

**Global** is a public chat room over the internet, shared by everyone running
Camillia for MeshCore or
[Camillia for Meshtastic](https://github.com/oumike/camillia-mt). It is at the
top of the channel list. The two firmwares cannot hear each other by radio;
Global is where they meet.

- **It needs Wi-Fi with internet.** Without it you can still read what arrived
  earlier, but sending says **Offline: Global needs internet**.
- **It never uses the radio.** Nothing passes between Global and your mesh, in
  either direction, and the MeshCore phone app does not show it.
- **It is not private.** Anyone can read it or pose as someone else. Your
  location is never sent there.
- **Your node name is announced there** whenever the device is online with
  Global on, which it is unless you turn it off.
- A message carries up to 200 bytes. A sent message gets no delivery mark. The
  last 64 messages are kept through a restart; ones sent while you were offline
  do not arrive later.
- **Reactions** show under the message they answer, with a count when more than
  one person picked the same emoji. To send one, select a message and press
  **E**.
- There are no direct messages over Global. Camillia for Meshtastic users who
  set their signature policy to Strict do not see messages from this firmware.

To turn it off: **Settings → Connections → Global channel**, or **A** while
reading it, then **(T)urn off Global**.

## Writing a message

Press **Space** on the chat screen (or reply to a message) to open the
compose box. Its title says **New Message**, **Reply**, **Command** or **Room
post**, followed by where it goes.

| Key | Effect |
| --- | --- |
| **Enter** | Sends. |
| **Backspace** | Deletes a character. On an empty box, cancels. |
| **Esc** | Closes. |
| **Alt+Backspace** | Clears the draft and closes. |
| **Trackball** | Moves the text cursor. |

A counter shows how many bytes are left (**N left**). Channel messages are sent
as `name: text`, so a longer node name leaves less room. Text beyond the limit
is cut at a whole character.

If sending fails you see **Send failed. Enter=Retry**. Your text is kept, so
press Enter to try again.

### Emoji

- In the compose box, tap the **😀** button to open the emoji tray. The emoji
  you pick is inserted at the cursor. The button isn't shown when you write a
  repeater command.
- On the chat screen, **E** opens the tray in send mode: the emoji you pick is
  sent on its own. On **Global**, with a message selected, it goes out as a
  reaction to that message instead.

In the tray, move with the trackball and press Enter; Backspace closes it.

## Message marks and repeats heard

Each message you send carries a mark:

| Mark | Meaning |
| --- | --- |
| `...` | Waiting for an acknowledgement |
| `[A]` | Delivered: the other node acknowledged it |
| `!` | Not acknowledged after every retry |

Channel messages are not acknowledged, so they get no mark.

After the mark, **↻N** counts the repeaters heard passing your message on.
For channel posts this is the best sign that your message got out. Select one
of your own messages and press Enter (or tap it again) to open **Repeats
heard**. It lists them as **Repeaters heard: N** with their names, or says **No
repeater has been heard passing this on yet.**

## Direct messages

Direct messages are in the channel list, below the channels, each with an
envelope and the contact's name. They open and work like a channel: pick one
from the list, press **Space** to write, and select a message to see its
details. **Edit** in Channel Actions is for channels only.

To start a new conversation, open **Contacts** (**N**), pick someone and press
**D**. Once there is a message in it, it stays in the channel list, which holds
up to 24 conversations.
To write to someone who is no longer a contact, wait until their next advert
adds them back.

Your own direct messages show the same marks and **↻N** as channel posts.
Select one to see which repeaters were heard.

Command lines to repeaters are not listed here. They have their own screen: see
[Repeater admin](#repeater-admin).

## Contacts

Press **N** for **Contacts (N)**. Favourites come first, marked `* `, then the
rest by when they were last heard. Each row shows an icon for the node type
(chat, repeater, room server or sensor), its route (**flood**, **direct** or
**N hops**) and when it was last heard (**now**, **5m**, **2h**, **3d**).

New nodes are added automatically when they advert, as set in
[Settings → Contacts](#contacts-1). The device holds up to 350 contacts.

| Key | Effect |
| --- | --- |
| **Enter** | Info screen for the selected contact |
| **D** or **Space** | Direct message (command line for a repeater, posts for a room) |
| **P** | Show path |
| **R** | Reset path |
| **F** | Favourite / unfavourite |
| **L** | Locate on the map |
| **T** | Telemetry sharing |
| **X** | Delete |
| **I** | Log in (repeaters and room servers) |
| **S** | Repeaters & rooms list |
| **M** | Contact map |
| **G** | Location menu |
| **Backspace** | Back |

### Info screen

The info screen shows **Type**, **Key** (the start of the public key),
**Heard**, **Route**, **Position** and **Favourite**. **D**, **P**, **R**,
**F**, **L**, **T**, **X** and **I** do the same here as in the list, and boards
with a keyboard show them at the bottom of the screen. **Enter** opens the same
actions as a menu. Boards with a touchscreen have **Actions** and **Back**
buttons too.

### Actions menu

| Action | What it does |
| --- | --- |
| **Log (i)n** | Repeaters and room servers only: log in with a password. See [Repeaters and room servers](#repeaters-and-room-servers). |
| **(D)irect message** | Opens your conversation with this contact in the chat. For a repeater it reads **(D) Command line** and opens the [repeater screen](#repeater-admin); for a room server, **(D) Room posts**. |
| **Show (p)ath** | Lists the repeaters a direct message takes. Otherwise it says **In direct radio range, no repeaters between.** or **No path known. Messages flood until one is learned.** |
| **(R)eset path** | Forgets the learned route: **Path reset. The next message floods and learns a new one.** Use it when messages stop getting through after the network changed. |
| **(F)avourite** / **Un(f)avourite** | Pins the contact to the top of the list. |
| **(L)ocate** | Shows the contact on the map, if its adverts carry a position. Otherwise: **No position in this contact's adverts.** |
| **(T)elemetry sharing** | **Telemetry they may request**: tick **Battery** (**b**), **Location** (**l**) and **Environment** (**e**) for this contact. Applies to telemetry types set to **Per contact** in [Settings → Telemetry](#telemetry). |
| **(X) Delete** | Asks **Delete contact?** with **(N)o, keep** / **(Y)es, delete**. Deleting also removes your direct-message thread with them. |

With no contacts yet, the list explains that nodes appear when they advert, and
that you can send your own from Channel Actions (**A**).

## Maps and location

### The map

**L** on a contact (**Locate: name**) or **M** in Contacts (**Contact map: N
located**) opens the map. The contact map shows every contact with a position,
centered on you.

Map tiles come from the SD card cache at `/camillia/map_tiles/z/x/y.png`, or are
downloaded through `maps.camillia.sumat.org` when the device is connected to a
Wi-Fi network. Without either you see **Waiting for Wi-Fi...** or **Map
unavailable**. Map data © OpenStreetMap.

| Key | Effect |
| --- | --- |
| Trackball, arrows, **i**/**j**/**k**/**l**, or drag | Pan |
| **m**, **+**, **=** | Zoom in |
| **n**, **-** | Zoom out |
| **H** or **C** | Recenter |
| **Space** | Back to the starting view |
| **G** | Location menu |
| **Enter**, **Backspace** or **Esc** | Close |

### Location menu

**G** in Contacts or on the map opens **Location**. The title shows the GPS
state: **GPS off**, your coordinates with the satellite count, **Last fix ...**,
or **Searching for GPS fix...**. The rows are:

- **(G)PS: on/off:** turns the GPS receiver on or off.
- **(S)hare in adverts: on/off:** puts your position in your adverts so others
  can see you on their map. Off by default.

## Repeaters and room servers

Press **S** in Contacts for **Repeaters & rooms**. It lists the repeaters and
room servers you know. Its first row, **Heard recently**, opens a live list of
every node by its last advert.

| Key | Effect |
| --- | --- |
| **Enter** | Open the server (or, in the live list, message or log in) |
| **I** | Log in |
| **Backspace** | Back |

### Logging in

Log in from this list, or with **Log (i)n** on a contact. Type the password in
**Log in: name** (up to 15 characters); leave it blank to log in as a guest. You
then see **Logging in...**. If the password is wrong or the server can't be
reached: **Login failed: wrong password, or the server is out of reach.**
Logins last until the device restarts.

### Repeater admin

Opening a repeater shows its own full-screen page, titled with its name. It has
two views, and **Left/Right** switches between them:

- **Console:** the commands you sent (`> ver`) and the repeater's replies.
  Press **Space** to write a command, for example `ver`, `clock` or `get name`.
  Commands need the admin password; as a guest you see **Commands need the admin
  password. I to log in again.**
- **Status:** the route, whether you are admin or guest, the repeater's status
  and its **Neighbours** (up to 10, with SNR and how long ago each was heard).

| Key | Effect |
| --- | --- |
| **Space** or **Enter** | Write a command |
| **C** | Console |
| **R** | Status, refreshed |
| **N** | Neighbours, refreshed |
| **I** | Log in again |
| **Left/Right** | Switch between the console and the status |
| **Up/Down** | Scroll |
| **Backspace** | Back |

While waiting you see **Asking...**; then the answer, **No reply.**, **Reply not
understood.** or **None heard.**

### Room servers

A room server opens like a direct-message thread. What you write is a **Room
post**, which the server shares with everyone logged in to the room.

## Tools

Press **L** for **Tools**. Pick with the arrows and Enter, or press the letter.

| Tool | What it shows |
| --- | --- |
| **(U) Chan. Utils** | **Channel utilization (%)** over time: total channel use (ChUtil) and your own transmit time (AirTx), sampled every 10 seconds. |
| **(S) Signal** | **Signal: SNR (dB) / RSSI (dBm)** of each received packet, with the noise floor and the latest values. |
| **(D) Discovery** | Asks nearby nodes to answer and lists each with how well you hear each other: `them X dB / us Y dB`. |
| **(Q) Quick settings** | The T-LoRa Pager and M9 only: the [Quick settings](#quick-settings) panel. |

In Discovery the status reads **Listening... N heard**, then **N heard. D to
scan again.** Press **Enter** on a row to open that contact, or **D** to scan
again.

## Settings

Press **F** for **Settings**. It opens on a button for each group of settings
below: move with the arrows and press **Enter**, or tap one, to list its rows.

In a group, move with Up/Down. **Enter** changes the selected row, and
**Left/Right** steps a value in place or flips an on/off. **Backspace**, or
**Back** on a touch screen, returns to the buttons. Changes apply at once.

### Radio & Identity

Radio settings must match the mesh you want to talk to. They take effect
immediately.

| Row | What it does | Default |
| --- | --- | --- |
| **Node name** | Your name in adverts and channel posts (1 to 31 bytes). | First 4 key bytes in hex |
| **Preset** | Sets frequency, bandwidth, SF and CR for a region. Reads **Custom** when the values match no preset. | Custom |
| **Frequency** | MHz, 150 to 960. | 869.618 |
| **Bandwidth** | 7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125, 250 or 500 kHz. | 62.5 |
| **Spreading factor** | 5 to 12. | 8 |
| **Coding rate** | 4/5 to 4/8. | 4/5 |
| **TX power** | dBm, -9 to 22. Not part of the preset. On a LoRa Pager 1W, -1 to 30. | 22 |
| **LoRa module** | Mesh Deck with a LoRa Pager only. See [below](#mesh-deck-with-a-lora-pager). | LoRa Pager |
| **High power** | LoRa Pager 1W only. | On |
| **Antenna** | T-Display P4 only: **Internal** or **External**. See [below](#t-display-p4-antenna). | Internal |
| **Send advert** | **(Z)ero-hop** or **(F)lood**. | |

Presets:

| Preset | MHz | kHz | SF | CR |
| --- | --- | --- | --- | --- |
| Australia | 915.8 | 250 | 10 | 4/5 |
| Australia (Mid) | 915.075 | 125 | 9 | 4/5 |
| Australia (Narrow) | 916.575 | 62.5 | 7 | 4/8 |
| Australia: SA, WA | 923.125 | 62.5 | 8 | 4/8 |
| Australia: QLD | 923.125 | 62.5 | 8 | 4/5 |
| Australia: NSW (SF11) | 915.8 | 250 | 11 | 4/5 |
| New Zealand | 917.375 | 250 | 11 | 4/5 |
| New Zealand (Narrow) | 917.375 | 62.5 | 7 | 4/5 |
| EU/UK (Narrow) | 869.618 | 62.5 | 8 | 4/8 |
| EU/UK (Deprecated) | 869.525 | 250 | 11 | 4/5 |
| Switzerland (Narrow) | 869.618 | 62.5 | 8 | 4/8 |
| Czech Republic (Narrow) | 869.432 | 62.5 | 7 | 4/5 |
| Slovakia (Narrow) | 869.618 | 62.5 | 7 | 4/5 |
| Portugal (Narrow) | 869.618 | 62.5 | 7 | 4/6 |
| EU 433MHz (Long Range) | 433.65 | 250 | 11 | 4/5 |
| US/Canada | 910.525 | 62.5 | 7 | 4/5 |
| USA: SoCal (Community) | 927.875 | 62.5 | 7 | 4/5 |
| USA: San Francisco (Community) | 910.525 | 62.5 | 7 | 4/5 |
| USA: Sacramento (Community) | 909.875 | 62.5 | 9 | 4/5 |
| USA: Pacific NW (Community) | 910.525 | 62.5 | 7 | 4/5 |
| Brazil | 923.125 | 62.5 | 8 | 4/8 |

#### Mesh Deck with a LoRa Pager

The Mesh Deck finds a LoRa Pager by itself when it starts. The Pager adds a
buzzer (the **Sound & Alerts** settings), a vibration motor (**Sound & Alerts → Vibration**: Off,
Pulse, Gentle, Long or Heartbeat) and a microSD slot, used for maps and for
exporting settings. Without a Pager those settings are hidden.

**LoRa module** says which Pager is fitted, because the device cannot tell them
apart. Set it to **LoRa Pager 1W** if you have the 1W. TX power is then shown as
the power leaving the antenna socket: the radio's own setting plus about 8 dB
from the amplifier. Changing this does not change what the radio is told, only
the number shown. If you have a 1W and leave this on **LoRa Pager**, it
transmits about 8 dB more than the screen says.

**High power** off holds the 1W to 22 dBm, for longer battery life and less
heat. A higher TX power is lowered to fit; turning it back on does not raise it
again. Check what your region allows before using 30 dBm.

The MeshCore phone app and exported settings carry the radio's own setting,
without the 8 dB.

#### T-Display P4 antenna

**External** uses the antenna socket. Attach an antenna first: transmitting with
nothing in the socket can damage the radio, so the device asks before switching.
Going back to **Internal** never asks. The change is immediate and is kept across
restarts. The web config has the same choice under **Radio & identity**. An
import that would switch to **External** asks first too; answer **No** and the
rest is imported with the antenna left on **Internal**.

### Channels

Opens the channel list, the same one as **Channel Actions → Manage channels**.
See [Adding and editing channels](#adding-and-editing-channels).

### Connections

| Row | What it does | Default |
| --- | --- | --- |
| **Wi-Fi** | Turns Wi-Fi on or off. | On |
| **Wi-Fi network** | Picks a saved network, **Device hotspot (web config)**, or **Scan for networks...** to join a new one (WPA passwords are 8 to 63 characters). A new network is saved once the device connects. | None |
| **IP address** | The address on the Wi-Fi network, when connected. | |
| **Global channel** | The internet chat room, see [Global](#global). A tick shows it is connected. | On |
| **Web config** | Starts the web config. Once it runs, Enter offers **(S)how address**, **(F)orget allowed browsers** and **(T)urn off**. See [Web config](#web-config). | Off |

When the battery runs critically low, the device turns Wi-Fi off to save power
(**Wi-Fi is off to save the battery.**). It comes back after a restart.

### Companion

| Row | What it does | Default |
| --- | --- | --- |
| **Bluetooth** | Lets the MeshCore phone app connect over Bluetooth. | Off |
| **Bluetooth PIN** | The pairing PIN. **(C)hange PIN** (six digits, not starting with 0) or **(N)ew random PIN**. | Random, picked on first use |
| **USB companion** | Lets the phone app connect over USB. While on, the serial console stops taking commands. | Off |

See [Using the MeshCore phone app](#using-the-meshcore-phone-app).

### Location

| Row | What it does | Default |
| --- | --- | --- |
| **GPS** | Turns the GPS receiver on or off. | On |
| **Share location** | Includes your position in adverts. | Off |
| **Manual position** | A fixed position used when GPS has no fix, typed as `latitude, longitude` (for example `51.5, -0.12`). Clear it to remove. | Not set |

### Contacts

| Row | What it does | Default |
| --- | --- | --- |
| **Auto-add** | **All**: every node that adverts becomes a contact. **Selected types**: only the types under **Auto-add types**. | All |
| **Auto-add types** | Chat, Repeater, Room, Sensor. Used when Auto-add is Selected types. | |
| **Overwrite oldest** | When contacts are full, replace the oldest one. | On |
| **Auto-add max hops** | **No limit**, **Direct only**, or **Up to N hops**. | No limit |
| **Heard nodes** | Nodes heard but not added. Pick one to add it (**Add a heard node**). | |

### Telemetry

Who may request your **Battery**, **Location** and **Environment** telemetry.
Each one is **Deny**, **Per contact** (only contacts you allow in their
[telemetry sharing](#actions-menu)) or **Everyone**. All default to **Deny**.

### MeshCore advanced

Leave these alone unless your mesh asks you to change them.

| Row | What it does | Default |
| --- | --- | --- |
| **Airtime factor** | 0 to 9. MeshCore's airtime budget factor. | 1.0 |
| **RX delay base** | 0 to 20 (0 is off). MeshCore's receive delay base. | 0 |
| **Extra ACKs** | 0 to 2 extra acknowledgements sent for direct messages. | 0 |
| **RX boosted gain** | The radio's boosted receive gain. | On |
| **Client repeat** | Lets this handheld repeat packets. Works only on 433.000, 869.495 and 918.000 MHz. | Off |
| **Path hash size** | 1, 2 or 3 bytes per hop in routes. | 1 byte |
| **Flood scope** | Limits your flood messages to a named region (up to 30 characters). Empty for none. | Empty |

### Display

| Row | What it does | Default |
| --- | --- | --- |
| **Theme** | Pick a color theme; the squares show its background, panel and accent colors. The device asks first, then restarts to apply it. Each comes in Dark and Light: Camillia, Evergreen, Earthy, Solarized, Crimson Blue, Scarlet Pop, Ink Wash, Lavendar Fields, Wild Flowers, Quiet Luxury, Morning Dew, Winter Chill. | Camillia Dark |
| **Screen orientation** | Wio Tracker L2, CrowPanel 3.5" and T-Display P4 only. **Landscape**, **Portrait**, **Portrait 180** or **Landscape 180**; the 180 choices are the same shape upside down. The device asks first, then restarts to apply it. | Landscape; Portrait on the P4 |
| **Brightness** | 10 to 100%, in steps of 10. | 50% |
| **Screen timeout** | **Never**, 15 s, 30 s, 1, 2, 5, 10 or 30 min. | 30 s |
| **Clock** | 24-hour or 12-hour. | 24-hour |
| **Time zone** | Pick yours from the list; the summer time change is automatic. Shows **Custom** for a zone from an imported settings file. Not on the CardputerZero. | US Eastern |
| **Units** | **Metric** or **Imperial**. | Metric |
| **Nav bar** | Shows the bar of screen buttons, or hides it for a line of key hints. Not on touch-only boards, which always have the bar. | On for touch boards and the Tanmatsu |
| **Nav alignment** | **Center** puts the bar along the bottom; **Left** or **Right** makes it a column down that edge. | Center |
| **Channel panel** | Tanmatsu only. **Locked** keeps the channel list beside the chat; **Unlocked** opens it over the chat. | Locked |
| **Chat style** | How messages look: **Classic**, **Bubbles**, **Outline** or **IRC**. Applies at once. | Classic |

#### Setting the clock

Whenever Wi-Fi is connected, the clock sets itself over the internet (NTP) and
stays in step. A GPS fix sets it too. Pick your zone under **Time zone**, here or
in the web config. For a zone not in the list, or a time server other than
`pool.ntp.org`, edit `timezone` (a POSIX TZ string) and `ntp_server` in an
exported settings file and import it. On the CardputerZero the clock and zone
are the system's.

### Sound & Alerts

A new message plays the alert sound and buzzes the vibration motor, on boards
that have them. The T-Deck Pro has neither: its only alert is the keyboard
blink. The motor buzzes once for a channel, twice for a direct message
or a room post. Reactions, repeater command replies and your own messages stay
silent. The Mesh Deck needs a LoRa Pager for both.

| Row | What it does | Default |
| --- | --- | --- |
| **Mute alerts** | Silences the alert sound. Vibration has its own setting. | Off |
| **Alert sound** | **Default**, **Chirpy** or **Bass**. | Default |
| **Startup sound** | The tune played while the device starts. | On |
| **Volume** | How loud, in steps of 10%. Plays a sample. | |
| **Vibration** | Mesh Deck with a LoRa Pager only. **Off**, **Pulse**, **Gentle**, **Long** or **Heartbeat**. | Pulse |
| **Keyboard blink** | Blinks the light while something is unread: with the screen off, or at any time on the T-Deck Pro. Any key press stops it until the next message. T-Deck, T-Deck Pro and T-LoRa Pager only. | On |
| **Blink timeout** | Stops the blinking this long after the newest message: 5 or 30 seconds, 1, 5 or 30 minutes, or **Never**. T-Deck, T-Deck Pro and T-LoRa Pager only. | Never |

### Keyboard

On the T-Deck, T-Deck Pro, T-LoRa Pager and T-Display P4 (with its keyboard).

| Row | What it does | Default |
| --- | --- | --- |
| **Brightness** | **Low**, **Medium**, **High** or **Off**. Not on the T-LoRa Pager. **Alt+B** (T-Deck Pro) and **F7** (T-Display P4) still turn the light on and off. | Off on the T-Deck, High elsewhere |
| **Light timeout** | Turns the light off after this long without a key or touch: 10 or 30 seconds, 1, 2 or 5 minutes, or **Never**. The next key or touch brings it back. | Never |

### Firmware Update

| Row | What it does | Default |
| --- | --- | --- |
| **Check for updates** | Checks for a newer release (needs a Wi-Fi connection). Shows **Checking...**, then **Up to date (version)** or **version available**. Then **Install and restart** or **Not now**. | Shows the version you run |
| **Release channel** | **Auto** (follows the build you run), **Stable** or **Alpha**. | Auto |
| **Check on boot** | Checks for updates each time the device starts. | On |

If the device was installed by Launcher, checking for updates tells you to
**Update with Launcher (installed by Launcher)**. If it was installed without
the dual-slot layout, it says **OTA needs the factory image (flash layout)**. Reinstall from
the full image with the web flasher or `flash.sh` to get over-the-air updates.

### Data & Reset

| Row | What it does |
| --- | --- |
| **Export settings** | Writes your settings to the SD card, with your private key only if you tick **Export private key**. |
| **Import settings** | Reads settings back from the SD card. |
| **Factory reset** | Erases this firmware's data and restarts. |

See [Exporting and importing settings](#exporting-and-importing-settings) and
[Factory reset](#factory-reset).

### Help

**Keys and symbols** opens the [Help](#help-and-system-stats) screen.

### About

**Settings → Help → About** shows the firmware version, the device it runs on, who made it, and two QR
codes with their addresses printed under them: the Camillia for MeshCore page on
the website and the author's GitHub. Scan one with a phone to open it.

## Web config

The web config lets you change settings, chat and see the mesh from a phone or
computer browser.

### Starting it

Open **Settings → Connections → Web config** and press Enter.

- **If the device is connected to a Wi-Fi network,** it shows **Open
  http://address**. Open that address from a browser on the same network.
- **If Wi-Fi is off, no network is saved, or you picked Device hotspot (web
  config),** the device starts its own open hotspot named `Camillia-XXXX` and
  shows **Join Wi-Fi "Camillia-XXXX", then open http://address**.
- If it is still joining a network you see **Waiting for Wi-Fi "name". The
  address shows here once it joins.**

The web config keeps running until you turn it off (**Web config → (T)urn
off**) or restart. It keeps Wi-Fi fully awake, so it uses more battery; turn it
off when you are done.

### Allowing a browser

The first time a browser connects, it shows **Waiting for approval on the
device...** and the device shows **address wants to connect**:

- **(A)llow:** lets this browser in until the web config stops.
- **Al(w)ays allow:** remembers this browser, even after a restart.
- **(D)eny:** refuses it. That address can't ask again for a minute.

Not answering within 30 seconds counts as Deny. To revoke every remembered
browser, use **Web config → (F)orget allowed browsers**.

### Pages

The header shows your node name, a **KEY** chip (click to copy your public key),
the battery level and the GPS state.

| Page | What it has |
| --- | --- |
| **Config** | The same settings as on the device, in sections: **Radio & identity**, **Channels** (see below), **Location** (including manual latitude and longitude, typed or chosen with **Pick on map**), **Contacts**, **Telemetry**, **Companion**, **MeshCore advanced**, **Wi-Fi** (with the **Global channel** switch), and **Display** with a theme picker. Press **Save** to apply. Saving a new theme or screen orientation restarts the device; turn **Web config** on again there to come back. The Wi-Fi password field stays empty; leave it empty to keep the saved password. |
| **Live** | Updates every 2 seconds: stats, charts of channel utilization, SNR and RSSI, and **Recently heard**. |
| **Chat** | Pick a channel or conversation, read it and send messages. Your messages show the same delivery marks and **↻N** repeats. |
| **Nodes** | Your contacts and heard nodes on a map and in a list, with search and filters (Chat, Repeater, Room, Sensor, Other, Favourites, With location, Heard, not added). The map needs internet access in the browser. |
| **Utilities** | **Zero-hop advert** and **Flood advert**; **Discover** (listens for 12 seconds); **Take screenshot** (saves the device screen as a PNG); **Restart** (saves settings first). |
| **About** | The firmware version, the device it runs on, who made it, links to the website and GitHub, and a thank you to [wadamesh](https://github.com/ALLFATHER-BV/wadamesh), with the same QR codes as the device. They work offline, on the device's hotspot. |

In **Config → Channels** you can add, edit and delete channels, as in the
[channel editor](#adding-and-editing-channels) on the device. Each channel has
its own **Save channel** button, apart from the page's **Save**. The page never
shows a saved channel key: leave the key empty to keep it, or look it up on the
device. Copy a key made with **Generate key** before saving. The page is not
encrypted, so set private keys only on a Wi-Fi network you trust.

The web config never shows or exports your private key.

## Using the MeshCore phone app

The device can act as a companion radio for the official MeshCore app.

**Over Bluetooth:**

1. Turn on **Settings → Companion → Bluetooth**.
2. Note the **Bluetooth PIN**.
3. In the MeshCore app, connect to the device. Its Bluetooth name starts with
   `MeshCore-`. Enter the PIN when asked.

If Bluetooth won't start (**Not enough free memory to start Bluetooth. Turn
Wi-Fi off and try again.**), turn Wi-Fi off and try again.

**Over USB:** turn on **Settings → Companion → USB companion** and connect the app over USB
serial. While it is on, the serial console stops taking commands.

The app sees the same channel slots as the device.

## Exporting and importing settings

**Settings → Data & Reset → Export settings** asks for a file name in `/camillia/` on the SD
card:

- **mc-config.yaml**, the plain name, replaced on each export.
- **mc-config-YYYYMMDD-HHMMSS.yaml**, stamped with the local date and time, so
  older backups are kept. Without a set clock it is **mc-config-N.yaml**, the
  first unused number.

On the CardputerZero there is no separate SD card: the launcher app keeps
these files, and its map tiles, on its own disk, under `~/.config/camillia-mc/fs/`
(`/camillia/` here is `~/.config/camillia-mc/fs/camillia/`). Copy a file there to
import it. The desktop app asks where to save or open instead.

The file is plain text, one `key: value` per line. It holds the radio, node
name, channels, contacts, location, contact and telemetry options, companion, advanced,
Wi-Fi with your other saved networks, Global switch, display, navigation, sound, keyboard light
and firmware update settings. Contacts keep their favourite mark and telemetry
permissions, but not the route to them, which is found again. The file does not
hold your messages. **Channel keys and the Wi-Fi password are in it as plain text**, so
keep it private. Files exported before v0.4.1 hold no channels or
contacts.

To include your private key (to move your identity to another device), tick
**Export private key** (K) at the top of the same popup before choosing the name. It is off
every time. The device then warns that the file **holds your
private key: keep the card safe.** Without it, the file holds no key.

**Settings → Data & Reset → Import settings** looks on the SD card for:

- Camillia settings files (`.yaml`) in `/camillia/`;
- wadamesh backups and MeshCore app backups (`.json`, such as
  `meshcore-backup-YYYYMMDD-HHMMSS.json`) at the top of the card, in
  `/camillia/` or in `/SETTINGS/`.

With more than one file it asks **Import which file?**, newest first, with the
date and time each was made. That is the stamp in the file's name, or else the
file's date on the card; **No date** means it was saved with no clock set. Only
the 31 newest are listed. It then asks **Replace settings from the card?**, with
the file's name and date:

- **Import (restarts)** applies the settings. **Channels: N, contacts: M** above
  it is what the file holds. For a backup this row reads
  **Import (N channels, M contacts)** and leaves your private key alone.
- **Import, with private key (restarts)** appears when the file holds a key.
  It also replaces your identity.

The device always restarts after an import, so every setting takes effect.

An import adds the file's channels to empty slots, and its contacts to your
contact list while there is room. Channels with a key you already have are skipped. Contacts you
already have stay as they are, but get back the favourite mark and telemetry
permissions the file has for them. You see how many were added. From a backup the
device takes the node name, radio, position, GPS, location sharing, Wi-Fi and
the wadamesh mesh options; the rest of wadamesh's settings have no equivalent
here.

If some values are invalid, you see **Imported; N setting(s) were refused.**
A file that was cut short is refused whole (**Not a complete Camillia for
MeshCore settings file.**, or **Not a MeshCore backup file.**).

## Factory reset

**Settings → Data & Reset → Factory reset** asks **Erase identity, contacts, channels, messages
and settings?**. **Erase everything and restart** then:

- erases the device's own saved settings (the `cmc` and `cmc_id` storage areas),
  including remembered web-config browsers;
- deletes the identity, contacts, channels and message history, Global's included, stored under
  `/cmc/` on the device's flash;
- restarts with a new identity.

It does not touch anything else on the device, such as bmorcelli's Launcher and
its settings, or files on the SD card (including exported settings and map
tiles).

## Help and system stats

**P** (or **Settings → Help → Keys and symbols**) opens **Help**: the key shortcuts,
contact keys, message marks and the firmware version. Scroll it with Up/Down;
any other key closes it.

Pressing **I** five times quickly while Settings or a contact's info screen is
open shows a hidden system stats screen (CPU, memory and storage).

## Troubleshooting

**I can't hear anyone / no one hears me.**
Check that **Frequency**, **Bandwidth**, **Spreading factor** and **Coding
rate** match your local mesh exactly. The default (**Custom**) matches no
preset; pick your region's preset. Then send a flood advert. Use **Tools →
Signal** to confirm you receive packets, and check **↻N** on a channel post to
see whether repeaters pass it on.

**My direct messages show `!`.**
The other node did not acknowledge after every retry. Try **(R)eset path** on
the contact so the next message floods and learns a new route.

**A contact disappeared or shows "(not a contact)".**
Contacts can be replaced when the list is full and **Overwrite oldest** is on,
or you may have deleted it. It comes back when the node adverts again, if
auto-add allows it. Otherwise add it from **Settings → Contacts → Heard nodes**.

**The screen won't wake when I press keys.**
Only a trackball click wakes the screen.

**Web config doesn't load.**
Make sure your browser is on the same Wi-Fi network as the device (or joined to
the `Camillia-XXXX` hotspot) and is using the address shown on the device.
Answer the approval prompt on the device within 30 seconds. If you were denied,
wait a minute and reload.

**The map is blank.**
The device map needs a Wi-Fi network connection or cached tiles on the SD card.
The web config maps need internet access on the browser's side.

**Firmware Update says to use Launcher, or that OTA needs the factory image.**
See [Firmware Update](#firmware-update).

**The Mesh Deck says a microSD card blocks the radio.**
The LoRa Pager's card shares the radio's wiring, and some cards never let go of
it. Turn the device off, take the card out and start again. Try another card;
one that works elsewhere can still fail here.

**Bluetooth won't turn on.**
Turn Wi-Fi off and try again; both need memory.

**The device turned itself off.**
On the next boot it says **Device switched off last time: battery empty**.
Charge it. When the battery is low it shows **Battery low**, then **Battery
critical - shedding load**, and turns Wi-Fi off to stretch what remains.
