# Voice chat

Players talk with each other in named voice channels of the game server, no matter on which map or where on it
they are. Everybody in a channel hears everybody else. The voice goes over the normal game connection, so it works
wherever the game connects, through the WebSocket relay too.

The server has to support it: OpenMU's **Voice chat** plugin, which is off by default. On a server without it,
joining a channel says that the voice chat isn't available. The original client has no voice chat.

## Using it

Typed into the chat input:

| Command | What it does |
|---|---|
| `$voice join <name>` | Joins the voice channel with the name, creating it when nobody is in it yet. |
| `$voice leave` | Leaves the voice channel. |
| `$voice` | Asks for the name of the channel to join. |

- A channel name has letters, digits, spaces, hyphens and underscores, at least 3 characters (the server can ask
  for more) and at most 20 bytes. Names are the same channel no matter the case: *Lobby* and *lobby*.
- You are in at most one channel. Joining another leaves the previous one; going back to the character selection
  or disconnecting leaves it, too.
- Hold the push-to-talk key, **Y** by default, to speak. Nothing is recorded or sent while you don't hold it, or
  while you are typing in a text field.
- While you are in a channel, a panel at the right edge of the screen shows its name and members. Who speaks is
  green, you too while you hold the key.
- Without a microphone you can still listen; the panel says so.

Channels belong to one game server: players on another game server of the same OpenMU installation can't be heard,
even in a channel of the same name.

## Settings

In `config.ini`, section `[Voice]`:

| Key | Default | Meaning |
|---|---|---|
| `PushToTalkKey` | `Y` | The key to hold to speak: a letter, a digit, or `F1` to `F12`. |
| `VoiceVolume` | `8` | The volume of the other voices, `0` (off) to `10`. `8` plays them as they were recorded. |
| `InputDevice` | *(empty)* | A part of the name of the microphone to use; empty for the system's default. |
| `OutputDevice` | *(empty)* | A part of the name of the speakers to use; empty for the system's default. |

A device name that matches no device falls back to the default device; `MuError.log` says so.

## How the audio is handled

The voice is recorded at 16 kHz mono and encoded with Opus at 24 kbit/s, in frames of 20 ms, two to a message:
about 3 kB a second while you speak. The client library encodes and decodes it (Concentus, a port of Opus to C#),
so no native Opus library is needed. The server relays the messages to the other members as they are.

Each voice waits until 80 ms of it have arrived before it plays, so messages which come a little late don't cut it,
and it never lags more than 400 ms behind: what arrives beyond that is dropped. A message which the server dropped
(it does that when a speaker sends more than it allows) is made up from the previous ones when one or two are
missing; after a longer gap the voice just goes on.
