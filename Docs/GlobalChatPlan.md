# Global chat

2026-10-14

One text channel every player on the server shares, laid out like Rust's: a
feed in the bottom-left that is always on screen, and a text box that only
appears while the player is typing. Each line shows the sender's Steam avatar,
their name and the message.

The server keeps no log. It checks each message, stamps it with the sender's
Steam id and hands it to every client, and then forgets it. A player who joins
late starts with an empty feed.

Team chat, muting, blocking and profanity filtering are **not** part of this
pass. The per-controller fan-out below is what leaves room for them.

---

## Where things stand

Nothing exists yet. The pieces this builds on:

- `ACoopPlayerState` already carries the Steam id (`GetUniqueId()`), and on
  Steam `PlayerName` is already the Steam persona name. Both replicate to
  everyone.
- `APlayerCharacterController` already builds every HUD widget on the local
  controller only, and owns input mode through `SetUIInputEnabled`.
- `UPickupNotificationListWidget` already pools its rows rather than creating
  and destroying them.

---

## The message path

```
Client                          Server                              Every client
------                          ------                              ------------
Enter → Server_SendChatMessage(Text)
                                checks sender's rate
                                trims, strips control characters,
                                truncates to MaxMessageLength
                                drops it if empty
                                stamps the sender's Steam id from
                                their own PlayerState
                                for each player controller ──────→ Client_ReceiveChatMessage(SenderId, Text)
                         ←───── Client_ChatRateLimited (sender only, if refused)
```

### The client sends text only

The sender's identity comes from the connection the RPC arrived on, never from
the RPC itself. If the client put its own Steam id in the message, a modified
client could speak as anyone.

### The sender hears their own message back

The server sends the message to the sender as well. Nothing appears in the
sender's feed until the server has accepted it, so a refused message never
looks as if it went out, and every player sees lines in the same order.

### One client RPC per controller, not a multicast

The bandwidth is the same: a multicast on the game state also goes to every
connection. Going controller by controller is what lets a later pass skip
anyone who has muted or blocked the sender, or send only to a team.

### Server checks

All tunables are in `UChatSettings`.

| Check | Default | On failure |
| --- | --- | --- |
| Rate: at most `RateLimitCount` messages per `RateLimitWindowSeconds` | 5 per 5 s | Dropped. The sender gets one grey "You're sending messages too fast." line. |
| Length after trimming | `MaxMessageLength` = 256 | Truncated |
| Empty after trimming | — | Dropped silently |
| Control characters (newlines, tabs, ...) | — | Replaced with spaces |
| RPC validation: longer than 4× `MaxMessageLength` | — | Validation fails and the client is kicked. A normal client caps the text box at `MaxMessageLength`, so only a modified client gets here. |

The rate limit is a short list of send times on the server's copy of the
controller. That is at most `RateLimitCount` doubles per player, held for as
long as the controller exists.

`Client_ChatRateLimited` is unreliable. It is cosmetic, and a spammer flooding
it should not fill their own reliable buffer.

---

## Name and avatar (client only)

Both are looked up on the receiving client from the Steam id. Neither travels
in the message.

**Name.** The client looks the sender up in `GameState->PlayerArray` by unique
id and uses `PlayerName`. If the sender has already left, it asks Steam for
their persona name instead. Without Steam (PIE on the Null subsystem) the
`PlayerState` name is all there is, and a departed sender shows as "Unknown".

**Avatar.** `UChatAvatarSubsystem` (a game-instance subsystem) caches one
`UTexture2D` per Steam id for the whole session.

- First request for an id: `SteamFriends()->RequestUserInformation`, then
  `GetMediumFriendAvatar`. Steam usually answers "still loading" for anyone who
  isn't a friend.
- While anything is pending, a 0.5 s timer retries every pending id. When the
  image arrives, the subsystem builds a transient texture from
  `SteamUtils()->GetImageRGBA` and broadcasts `OnAvatarReady`. The chat widget
  swaps the image into any row showing that sender.
- After 30 s without an image, the id is given up on for the session, so a
  player with no avatar isn't asked for one forever.
- Until then, and for anyone without one, the row shows the placeholder, or
  a grey square if `PlaceholderAvatar` is unset. A reused row is always
  reset, so it never keeps the previous sender's avatar.

This polls rather than registering a Steam `AvatarImageLoaded_t` callback.
`STEAM_CALLBACK` members do not sit well inside a `UObject`, and a timer that
only runs while something is pending costs nothing.

The subsystem is not created on a dedicated server. Every Steam call is
guarded on `SteamFriends()`/`SteamUtils()` being available, so PIE without
Steam just shows placeholders.

---

## The widget

### Two states

| | Not focused (default) | Focused (Enter pressed) |
| --- | --- | --- |
| Input bar | Hidden (not collapsed, so the feed doesn't jump) | Visible, keyboard focus in the text box |
| Feed | Only lines newer than `MessageVisibleSeconds` (7 s); each fades over its last `MessageFadeSeconds` (0.5 s) | Every kept line at full opacity, clipped at the top of the feed area and scrollable |
| Input | Game input. The feed ignores the mouse. | `FInputModeUIOnly`: the character stops and keys go to the text box. The cursor is shown so the wheel can scroll the feed. |

### Keys

- **Enter**, not focused: focuses the chat. This is an Enhanced Input action
  (`ChatAction`) on the controller. It is ignored while a panel (inventory,
  crafting, container, pause) owns the mouse.
- **Enter**, focused: sends the text if there is any, clears the box and
  unfocuses. Enter on an empty box only unfocuses.
- **Esc**, focused: unfocuses without sending and keeps the text for next time.

While focused the viewport ignores game input (`UIOnly`), so these two keys
are caught in `UChatWidget::NativeOnPreviewKeyDown`, before the text box sees
them. That is also why Esc cannot reach the pause menu while chat is focused.

If a click moves keyboard focus off the text box while chat is focused, focus
is put straight back. Otherwise the player would be left in UI-only mode with
nothing listening for Enter or Esc.

Pressed keys are flushed on focus, so a held W doesn't keep walking.

Unfocusing hands input back the way the death screen does. The cursor stays up
if a panel or the death screen still wants it. Dying while chat is focused
unfocuses it first.

### Fading

Each row records its arrival time (real time, unaffected by pause or time
dilation). `UChatWidget::NativeTick` walks the rows from newest to oldest while
not focused, sets each row's opacity, and collapses expired rows. It stops at
the first row that was already expired and collapsed, because everything older
is too. In practice that is a handful of rows per frame on the client, and
nothing at all once the feed has gone quiet.

This uses the widget's tick rather than a timer per row. A fade needs a value
every frame anyway, and the tick never runs on a server.

Focusing shows every row. Unfocusing applies the age rule again straight away,
so old lines vanish rather than getting another 7 seconds.

### Rows

- At most `MaxFeedRows` (50). When the feed is full, the oldest row is moved to
  the bottom and reused. The feed allocates nothing after it fills.
- Each row is one `URichTextBlock`: `<Name>name</>: message`. Wrapped lines
  continue under the name, not under the avatar, as in Rust.
- **Escaping.** Both the name and the message have `&`, `"`, `<` and `>`
  escaped before formatting, so neither a message nor a Steam name can open a
  style tag.
- System lines (the rate-limit warning) hide the avatar and use the `<System>`
  style.

### Layout (in `WBP_Chat`)

```
Canvas (whole screen)
└─ VerticalBox  — anchored bottom-left, alignment (0, 1), size to content
   ├─ SizeBox   — MaxDesiredHeight ≈ 8 lines, width ≈ 520
   │  └─ ChatFeed (ScrollBox)
   └─ InputBar  (Border, see-through black)
      └─ ChatInput (EditableTextBox, transparent style)
```

The scroll box sizes to its content up to the size box's maximum, and the
vertical box grows upwards from the bottom-left anchor. So a few recent lines
sit just above the input bar, and a full feed is cut off at the top.

There is no background behind the feed.

---

## Classes

| Class | What it is |
| --- | --- |
| `UChatSettings` | `UDeveloperSettings`, Project Settings → Game → Chat. Length, rate limit, visible and fade seconds, max rows, avatar poll interval and give-up time. |
| `UChatAvatarSubsystem` | `UGameInstanceSubsystem`, not on dedicated servers. Steam avatar fetch and cache, persona name fallback. |
| `UChatWidget` | Base of `WBP_Chat`. Binds `ChatFeed`, `ChatInput`, `InputBar`. Focus state, keys, fading, row pool. |
| `UChatMessageWidget` | Base of `WBP_ChatMessage`. Binds `AvatarImage`, `MessageText`. Holds the placeholder avatar. |
| `APlayerCharacterController` | `ChatAction`, `ChatWidgetClass`, `Server_SendChatMessage`, `Client_ReceiveChatMessage`, `Client_ChatRateLimited`, `OpenChat`/`CloseChat`, the rate-limit history. |

---

## Build steps

1. `UChatSettings`. Add the `Steamworks` module to `CoopSurvival.Build.cs`.
2. Controller RPCs: `Server_SendChatMessage` (with validation, rate limit and
   sanitising), the fan-out to `Client_ReceiveChatMessage`, and
   `Client_ChatRateLimited`.
3. `UChatAvatarSubsystem`.
4. `UChatMessageWidget` and `UChatWidget`.
5. Controller wiring: create the widget on the local controller, bind
   `ChatAction`, `OpenChat`/`CloseChat`, unfocus on death.
6. Build with the editor closed. This adds classes and changes the Build.cs.
7. Editor (done 2026-10-14 through the editor MCP):
   - `/Game/Player/Input/IA_Chat` (Enter), added to
     `IMC_PlayerMappingContext` and set as `ChatAction` on
     `BP_PlayerCharacterController`
   - `/Game/UI/Chat/DT_ChatTextStyles`: `Default` (white), `Name` (muted
     gold) and `System` (grey italic) rows, Roboto Bold 14 with a drop shadow.
     Neutral colours on purpose, to stay clear of Rust's green.
   - `/Game/UI/Chat/WBP_ChatMessage`: 28 px `AvatarImage` and a wrapping
     `MessageText` using the style table. `PlaceholderAvatar` is unset, since
     the project has no avatar art yet, so a missing avatar shows as a grey
     square.
   - `/Game/UI/Chat/WBP_Chat`, laid out as above: input bar in see-through
     black (50% alpha), 520 px wide, feed capped at 270 px, 24 px in from the
     left and 150 px up from the bottom.
     `MessageWidgetClass` is `WBP_ChatMessage`.
   - `ChatWidgetClass` on `BP_PlayerCharacterController`
8. Test with two PIE clients and as listen-server host:
   - lines arrive on both screens, and the sender sees their own
   - six quick sends gives the warning
   - lines fade after 7 s and all come back on Enter
   - Esc keeps the text, and doesn't open the pause menu
   - placeholders show without Steam

   Then a real Steam session to check names and avatars.
