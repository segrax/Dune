# Room occupants and companions

At 190BD the actor panel has four rows. The second command changes with the actor, prisoner, follower and recruitment state. A resistant captive takes priority over recruitment. Command 149 repeats the last spoken section without advancing dialogue. Command 147 opens the map report for the selected chief at 15A03. The byte at DS:46F3 distinguishes return to the room from return to the strategy map.

The CD executable stores sixteen 16-byte actor records beginning at DS:0FD8. Their first two words match the player's location words DS:0004 and DS:0006. Indoors, these encode room, scene table, marker 80h and site number. Outside, they hold longitude and latitude.

| Actor field | Meaning |
| --- | --- |
| +00, +02 | Position |
| +04 | Conversation entry address in CS |
| +08, +0A | Most recent join and dismissal times |
| +0E | Actor ID |
| +0F | Flags, including 20h for contact and 40h for following |

`actors_refresh` reassigns temporary actors 12–15 from site and troop records. The ordinary menu lists occupants first and companions second. DS:0012 contains all present actors and DS:0010 contains followers. Their XOR selects the figures to draw inside a room.

The live room renderer reads the last roster even when movement has
suppressed a refresh. At 13D83 the game adds extra chief slots, rotates
each actor by the low four bits of the placement counter and falls back
to the first empty space on a collision. The DOS movement test compares
5,888 layouts with one through 23 slots. Scripted scenes instead provide
an ordered cast in the scene data.

## Troop portraits

Recruitment moves a speaker from actor 14 to actor 15. Both roles use the same troop number for the portrait. Routine `19123` divides that number by three. The remainder selects FRM1, FRM2 or FRM3 in the same order as the standing figures in PERS. The quotient selects the face, wrapping at 15 for FRM1 and 17 for the other sheets. Routine `1994F` selects its idle animation and `19E18` indexes its four mouth parts. Remote conversations use the contacted troop even when a different chief is in the room.

## Movement

The exit lookup in [gameplay.md](gameplay.md) works for every indoor room table. `actors_move` accepts positive destinations. The travel code handles exterior positioning separately. Before movement, the destination is placed at DS:000C, DS:0023 is set to event 1 and the actors in the old room get a chance to interrupt. `actors_relocate` copies matching companions to the new position before committing Paul's location. DS:000B holds the new room and DS:000D the previous one. Arrival uses event 5.

The first matching event supplies a line, then starts that actor's normal conversation. For example, leaving the opening room by the lower door without talking to Leto triggers phrase 31 and prevents the move. Advancing that conversation plays the opening line. At stage 6 Jessica can join Paul in room 4. Moving down twice through room 7 to room 2 triggers phrase 106. Continuing her dialogue reaches phrase 59 and unlocks the left exit.

## Invitations

A follow request scans the actor's fifth offset from the base of the eight-list group. A dismissal uses offset six. Both use the alternate 20h replay mask. Action 2 clears DS:47A5 and refuses the request. On acceptance, the actor flag, party mask, timestamps and icon slots at DS:1152 are updated. A third companion displaces the earliest one. The icon change is immediate in C. The original completes it when the conversation closes.

Gurney begins at site 13, room 2. His first introduction uses action 11 to advance the story to stage 1 and place Idaho at the palace. His follow request then yields phrase 370. The actor test covers this path and Jessica's acceptance and refusal conditions using the supplied archive and executable.

At 1474B, departure checks room event 7 before removing temporary companions.
The callback at 140E6 tests both actor flags 40h and 02h. It clears following,
records the separation time and removes the icon without asking the actor
to stay. The same callback handles Duncan at 1256A. A course change in the
air skips the departure event. The native host keeps the departure line
for display over the original location before the launch starts.

Pending cases include special combat positions, the deferred message queue,
and final battle scene transitions. Temporary troop representatives use their
own dialogue and recruitment controls.

## IDA functions and shared entries

| Address | IDA name | Evidence |
| --- | --- | --- |
| `13127` | `prepare_local_actors` | Resets actor slots 12 to 15 and enumerates location troops. |
| `1316E` | `assign_troop_actor` | Chooses a troop representative and records its position. |
| `1331E` | `refresh_location_variables` | Copies location fields into the low DS condition variables. |
| `13520` | `try_actor_reaction` | Stops after the first actor with a matching event. |
| `1366F` | `choose_companion` | Selects one of the two companion slots. |
| `136D3` | `check_room_event` | Passes the pending event to the occupants of the current room. |
| `140C3` | `relocate_followers` | Enumerates occupants before committing the new position. |
| `140C9` | `move_following_actor` | Updates both position words if flag 40h is set. |
| `140D5` | `dismiss_travel_companions` | Checks event 7 before removing temporary companions. |
| `1425B` | `reveal_location` | Clears hidden flag and counts newly discovered locations. |
| `1931A` | `talk_to_harah` | Selects actor eight. |
| `1931F` | `talk_to_baron` | Selects actor nine. |
| `19324` | `talk_to_feyd` | Selects actor ten. |
| `19329` | `talk_to_emperor` | Selects actor eleven. |
| `1932E` | `talk_to_captain` | Selects actor twelve after collecting troop context. |
| `1936F` | `talk_to_smuggler` | Selects actor thirteen. |
| `19373` | `talk_to_fremen` | Selects actor fourteen. |
| `1937E` | `talk_to_fremen_chief` | Selects a troop and actor fifteen. |
| `19533` | `ask_actor_to_stay` | Evaluates actor list six and checks the response. |
| `19556` | `stop_following` | Clears the actor flag and following mask bit. |
| `1956D` | `update_follow_timestamp` | Updates opposing timestamp if two ticks have elapsed. |
| `195E2` | `ask_actor_to_follow` | Evaluates actor list five before accepting. |
| `19655` | `remove_companion_icon` | Removes matching companion and compacts the two slots. |
| `19673` | `insert_companion_icon` | Adds companion or replaces the oldest of two. |
| `196F1` | `check_actor_event` | Prepares actor context before evaluating reactions. |
| `19702` | `scan_actor_event_list` | Selects actor list four. |
| `19761` | `scan_actor_list_seven` | Selects actor list seven and applies ordinary repeat rules. |
| `197CF` | `close_conversation` | Marks contact and updates companion controls. |
