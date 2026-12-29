# Chat channels

A chat channel is a group of players who read the same text. The client shows each channel as a tab. This guide explains what
the server does with them, how the code is organized and how to extend it.

## Kinds of channel

| Kind | Id for the client | Where it comes from | Who can use it | When it ends |
| --- | --- | --- | --- | --- |
| Configured | The one in the file | `chatchannels.xml` | The players that the script accepts | Never, also when it leaves the file |
| Party | Always `1` | The first time a member opens or lists it | The players of the party | When the party is disbanded |
| Guild | Always `0` | The first time a member opens or lists it | The players of the guild | Never |
| Private | `100` to `9999` | A premium player creates it | The owner and the invited players | When the owner closes it or leaves the game |

Nothing is saved. After a restart there are only the channels of the file, without members.

The same id can be a different channel for each player: `0` is always the guild of who asks. The id `65535` is only a line in the
list, "Private Chat Channel", for a premium player who does not own a private channel.

When a configured channel and a private channel have the same id, the configured one hides the other. Do not use the ids `0`,
`1`, `65534`, `65535` and `100` to `9999` in the file. The id `65534` is the tab of the livestream, which another system handles.

## What the server does

- **List**: guild, party, configured channels by id, private channels by id, and then the line that creates a private channel.
  Asking for the list makes nobody a member.
- **Open**: the player becomes a member. Opening a channel that is already open does nothing.
- **Close**: the player is not a member anymore. A player that the script refuses now can still close.
- **Talk**: the text goes to every member, the speaker too. Who is not a member cannot talk.
- **Invite**: the target can open the private channel, but does not become a member.
- **Exclude**: the target loses the invitation, leaves the channel, and the tab closes.
- **Connect again with the same character**: the player leaves every channel in the order configured, party, guild and private,
  and loses the invitations.
- **Leave the game**: the same, but the player leaves the party before, and the channel of the party with it.

Members are always visited in the order of their creature id. The others see who enters and leaves, except in a public channel.

The kind chooses the class of the text, which is its color:

| Kind | Class |
| --- | --- |
| Configured | The one that the client sent, and the script can change it |
| Party, private | Yellow |
| Guild | Orange above the first level of the guild, yellow for the others |

Who enters the guild channel receives the message of the day of the guild 150 ms later, when it is not empty.

## The file and the scripts

The file is `chatchannels/chatchannels.xml` in the core directory, and the scripts are in `chatchannels/scripts/`.

```xml
<channels>
	<channel id="3" name="World Chat" public="1" script="world_chat.lua" />
</channels>
```

A script can define these functions. All of them are optional.

| Function | When it runs | Answer |
| --- | --- | --- |
| `canJoin(player)` | Each time the server asks if the player can use the channel: list, open, close, talk, and `player:sendTextMessage` with a channel | `false` or `nil` refuses |
| `onJoin(player)` | Before the player becomes a member | `false` or `nil` refuses |
| `onLeave(player)` | After the player left and the others know it | Not used |
| `onSpeak(player, type, message)` | Before the text is sent, also when the speaker is not a member | `true` sends, a number or a text with a number sends with that class, anything else blocks |

A function that does not exist accepts. A function that fails refuses.

`/reload chat` reads the file again:

- a new channel is created, and one that exists receives the new name, visibility and functions;
- without the `script` attribute, or when the script does not load, the functions from before stay;
- every member enters again, so `onJoin` runs again. A member that it refuses leaves without any message;
- a channel that is not in the file anymore stays;
- when the file cannot be read, nothing changes.

## How the code is organized

The code is in `src/creatures/interactions/chat/`:

| File | Contents |
| --- | --- |
| `channel_rules.hpp` | The kinds, the key that finds a channel, and the table with one row for each kind |
| `channel_script.*` | `ChannelScript`: the functions of one Lua file and how to call them |
| `channel_presence.*` | `ChannelPresence`: for each player, the channels where they are a member, invited or owner |
| `chat_channel.*` | `ChatChannel`: the members, the owner and the guests of one channel, and what each one is told |
| `chat.*` | `Chat`: owns the channels, decides which one an id means, creates and ends them |

- `Chat` keeps all the channels in one map. The key is the kind and a number: the id in the file, the number of the party, the
  id of the guild or the id of the private channel.
- `Party` has a number of its own. The chat does not keep the party, so the party ends when its players leave it.
- Only `ChatChannel` changes `ChannelPresence`, in the same function that changes its own lists.
- A channel keeps its members and guests in memory until they leave.

### Why it is organized this way

| Choice | Reason | Cost | When another one is better |
| --- | --- | --- | --- |
| One class for all the kinds | Entering, leaving and talking are the same for all. What changes is data. | Every channel has the space for an owner and a script, also when it does not use them. | If a kind needs steps of its own, and not only other values, a type for each kind is easier to read. |
| A table with the rules of each kind | All the differences are in one place, and the build fails when a kind has no row. | A rule that needs data from the player still needs code. | With two kinds that never change, an `if` is enough. |
| One map with a composed key | Finding, creating and ending a channel is written once. | A search passes by the channels of all the kinds. | If one kind has many more channels than the others and is searched all the time, give it its own container. |
| `ChannelPresence` | A logout visits only the channels of the player, and nobody looks for the owner in every channel. | The same fact is in two places, the channel and the presence, and they must change together. | If the server had only a few channels, visiting all of them would be simpler. |
| The script as a value inside the channel | The channel does not know Lua, and a channel without a script has no special case. | The functions of a script that was replaced stay in the Lua state until the server stops. | If channels are created and removed all the time with scripts, the script must also release its functions. |

### Calls that come back

A script can open and close channels, or load the file again, while the server is in the middle of an operation. For this
reason:

- `Chat` does not keep an iterator while a script can run. The logout asks for the next channel after the last key, so it stays
  correct when a script opens or closes channels. A script must not open a channel for a player who is leaving the game: the
  logout does not go back to a channel that comes before the current one;
- a channel does not call a script while it goes through its members;
- `onLeave` runs when the player is already out;
- the channel is held by a `std::shared_ptr` during the whole operation;
- the delayed message of the day keeps only the id of the player.

## Adding a kind of channel

1. Add the kind to `ChannelKind`, after `Configured`. The place in the list is its turn when a player leaves all the channels.
2. Add its row to `channelRules`. A kind that belongs to a group of players needs a `sharedId`, with its own constant in
   `utils/const.hpp`: all its channels use this id with the client. Without a `sharedId`, the id is the number of the channel, so
   the number must fit in 16 bits and `Chat::getChannel` must look for the kind too.
3. If the channel belongs to a group of players, as a guild does, add the group to `findGroup` in `chat.cpp`. It gives the number
   and the name. The number must not be used again by another group while the server runs.
4. Add the kind to `Chat::getChannelList`, where it must appear.
5. If its channels must end, add a function to `Chat` as `deletePartyChannel`, which only ends the one of a party, and call it
   from the system that owns the group, as `Party::disband` does.
6. Add a test in `tests/unit/creatures/chat/`.

For another difference between the kinds, add a field to `ChannelRule` and read it in the place that needs it. Compare kinds
only where the code finds the group of a player.

## Adding a callback

1. Add its number and its function to `ChannelScript`, and read it in `ChannelScript::load`. `beginCall` prepares the call.
2. Decide what happens without the callback, when it fails, and when too many scripts are running.
3. Call it from `ChatChannel`, never while going through the members.
4. Add the function to the table of this guide, and test it when it is absent, accepts, refuses and fails.
