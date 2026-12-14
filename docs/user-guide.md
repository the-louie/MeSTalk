# MeSTalk user guide

MeSTalk works like the IRC client irssi: every channel and every private chat has its own
full-screen window, and you switch between them with the function keys. Anything you type that starts
with `/` is a command; anything else is sent to the window you are in.

MeSTalk runs in **ST Medium** or **ST High** resolution (80 columns by 25 rows).

## The screen

```
 MeSTalk - Public                                   <- title bar: this window
 ...
 13:18 <Mia> 73!                                    <- time, sender, text
 13:19 <Mega STE> Hello from a Mega STE    [sent]   <- your line and how it went
 [13:19] [F2 Public] [Act: 3,4]                     <- status bar
 [Public] _                                         <- input line
```

- **Status bar:** the clock, the window you are in, and **Act:** the numbers of other windows with
  new lines. A number in yellow means new messages there.
- **Marks on your own lines:** `[...]` waiting for the radio, `[sent]` the radio sent it,
  `[delivered]` the other node confirmed a private message, `[failed]` it was not delivered.
- `-- more --` in the status bar: you have scrolled up; Clr/Home goes back to the newest line.

## Windows

| Window | What |
|---|---|
| **F1, control** | The link, the radio, the node and its settings at the top; commands and their answers, new contacts and other events below |
| **F2, Public** | MeshCore's public channel |
| **F3 onwards** | Your other channels, then private chats, in the order they open |

## Keys

| Key | Does |
|---|---|
| F1 to F10 | Go to window 1 to 10 |
| Ctrl+F1 to Ctrl+F10 | Go to window 11 to 20 |
| Alt+1 to Alt+0 | Go to window 1 to 10 |
| Up, Down | Scroll the window |
| Clr/Home | Back to the newest line |
| Left, Right, Backspace, Delete | Edit the input line |
| Return | Send the line, or run the command |
| Help | Every command, in a box. Up and Down scroll it, any other key closes it |

## Commands

Commands can be typed in any window unless the table says otherwise.

### Channels and chats

| Command | Does |
|---|---|
| `/join #name` | Join a hashtag channel and open its window. The channel's key comes from its name, so everyone who joins `#name` hears each other |
| `/part [#name]` | Leave this channel, or `#name`. In a private chat, closes the window |
| `/msg <name> [text]` | Open a private chat with a contact, and send text if given. `/query` is the same |
| `/list` | The open windows, with their F keys and how many new lines each has |
| `/names [start]` | Your contacts, with hops: `[2]` two hops away, `[-]` no known route, `*` a repeater or room. `start` lists the names that begin with it. `/who` is the same |
| `/whois <name>` | One contact: type, key, route, when it last announced itself, and its position if it gave one |
| `/ignore [name]` | Hide a contact's lines; without a name, lists who is ignored |
| `/unignore <name>` | Show them again |

### Windows

| Command | Does |
|---|---|
| `/win <n>`, `/win next`, `/win prev` | Go to a window by number, or the next or previous one |
| `/close` | Close this window. A channel stays joined; `/join` opens it again |
| `/clear` | Forget this window's lines |
| `/lastlog <text>` | Show this window's lines that contain the text |

### Radio and node

| Command | Does |
|---|---|
| `/name <name>` | The node's name, up to 31 bytes. `/nick` is the same |
| `/radio <MHz> <kHz> <SF> <CR>` | Frequency, bandwidth, spreading factor and coding rate, for example `/radio 869.525 62.5 8 8`. Use your local mesh's settings |
| `/power <dBm>` | Transmit power, for example `/power 14` |
| `/advert` | Announce this node to its neighbours; `/advert flood` announces it across the whole mesh |
| `/forget <name>` | Remove a contact from the radio |
| `/resetpath <name>` | Forget the route to a contact; the next message to it floods and finds a new route |
| `/battery` | The radio's battery voltage and storage use (on USB power: "not measured") |
| `/scope [region\|none]` | Flood scope; see below |

### Program

| Command | Does |
|---|---|
| `/port`, `/port 1`, `/port 2` | Look for the radio again: on both ports, or only on Modem 1 or Modem 2. `/reconnect` is the same |
| `/keys <layout>` | Keyboard layout: `us`, `uk`, `de`, `it`, `se` (also Finnish), `no`, `dk`, or `tos` for TOS's own table. Saved in `MESTALK.INF` |
| `/tz <hours>` | Your time zone, as hours from UTC: `/tz +1` for Central Europe in winter, `/tz -5` for New York. Saved in `MESTALK.INF`; `/tz` alone shows it. See "The clock" below |
| `/help` | The command list in F1. The Help key shows it in a box |
| `/quit` | End MeSTalk |

## Flood scope

MeshCore can limit a message that floods across the mesh to the repeaters of one **region**, for
example `se-jkp`. Only those repeaters pass it on. A scope only changes how far your own messages
travel; you still receive everything. The region's key is made from its name, the same way as a
hashtag channel's.

- **In F1:** `/scope se-jkp` sets the radio's own scope for everything it floods. The radio keeps it
  after a restart, and F1's Settings line ends with `scope se-jkp`. `/scope none` clears it. `/scope`
  alone shows it, and every channel that has its own.
- **In a channel window:** `/scope se-jkg` gives that channel its own scope. MeSTalk saves it in
  `MESTALK.INF` (16 channels at most). The stock firmware has only one scope for the whole radio, so
  before each line sent in that channel MeSTalk sets the channel's scope, and afterwards it sets the
  radio's own scope back. `/scope none` in that window returns the channel to the radio's scope.

You can write the region as `se-jkp` or `#se-jkp`.

## The clock

MeshCore radios keep the time in UTC, and the phone app sets it when it connects. When MeSTalk starts,
it reads the radio's clock and, if the clock has been set, sets the Atari's clock from it: both the
system time and the Mega STE's battery-backed clock. F1 then says, for example,
"Clock set from the radio: 2026-12-14 13:30, UTC+1 (/tz)."

- Set your time zone once with `/tz`, for example `/tz +1`. It is saved, and the clock is set again at
  once. Summer time is not automatic: change it with `/tz +2` in summer.
- A radio that has never been given the time counts from 2024-05-15 after power-on. MeSTalk ignores a
  radio clock earlier than 2026 and leaves the Atari's clock as it is.

## Characters

MeshCore text is UTF-8; the Atari has its own 8-bit character set. MeSTalk converts both ways: å ä ö
æ ø ü é ß £ and the other letters the Atari font has arrive and go out correctly. A character the
Atari cannot show appears as `?`, for example an emoji in a node's name.

A line can be up to 160 bytes after conversion to UTF-8 (å, ä and ö take 2 bytes each). In a
channel the radio puts your node's name and ": " in front, so the limit there is 160 minus those.
Longer lines are not sent, and MeSTalk says how many bytes too long they are.

## Settings file: MESTALK.INF

MeSTalk keeps its settings in `MESTALK.INF`, in the root of the drive it runs from. It is a text file
of `name=value` lines:

```
# MeSTalk settings: name=value, one a line
keys=it
tz=+1
chscope=se-jkp #test-se-jkp
```

- `keys=` the keyboard layout (`/keys`). Without a file, MeSTalk uses Swedish.
- `tz=` the time zone in hours from UTC (`/tz`), for example `tz=+1`. Without it, UTC.
- `chscope=<region> <channel>` a channel's own flood scope (`/scope` in that channel).

The radio keeps its own settings (name, radio settings, channels, contacts) itself, so they survive a
change of computer.

## When the radio goes away

MeSTalk asks the radio for its clock when the line has been quiet for 15 seconds. If two asks go
unanswered, F1 says "Lost the radio: it stopped answering. Looking for it again." and MeSTalk
searches both ports until the radio answers again. When the radio resets, its boot text comes down
the line; MeSTalk sees it, says "The radio restarted; starting again.", and starts the session again.
