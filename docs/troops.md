# Recruiting and assigning troops

The supplied game stores 67 troop records of 27 bytes at DS:08AA. IDs are one-based. DS:4756 points to the available independent troop, while DS:4758 contains pointers to local allied chiefs. DS:476C selects a chief when more than one is available. The raw troop lookup and the room participant list serve different purposes. The player meets actor 14 for recruitment and gives orders to actor 15.

## Remote commands

The menu at 1780A selects a separate layout for out-of-range or marching
troops. For stationary troops, 17847 updates report (77), assignment
(79 or 86), equipment (78), dispatch (80) and return (83). Waiting units
use 86, including liberated fighters with task 0x22. Assign them a job
before attempting dispatch. A hostile fort's stock remains unavailable
until capture. The DOS probe compares the command flags in 2,048 states.

## First recruitment

`troop_select` prepares the low DS variables that CONDIT.HSQ reads. The selected troop's job occupies DS:002F and the full task byte occupies DS:0030. The effective morale at DS:0036 includes state-dependent modifiers. The current skill is read via the task's upper two occupation bits. Location variables come from `economy_location`.

Command 150 enters `195C1`. When funds reach 1000 and the player's support is at most 100, the program compares (100 − support) / 4 with effective morale. A higher threshold selects event 2. Otherwise the offer uses event 0. Actor 14 list five supplies the response and DS:47A5 decides whether the troop joins.

On acceptance `166CE` increments DS:0028 and raises support at DS:0029. Each fourth point raises allied morale. The troop initially receives job 2, the waiting state. Its counters reset and its recruitment day is recorded. A site with no territory radius gains radius two. The program updates the temporary room actors and selects the newly recruited chief.

| Site | Troop | Initial offer | Spice order |
| --- | ---: | --- | --- |
| 13 | 1 | Bank 2, phrase 233 | Mining, phrase 399 |
| 14 | 2 | Bank 2, phrase 233 | Mining, phrase 400 |
| 12 | 3 | Phrase 235 initially, 234 at stage 4 | Prospecting, phrase 390 |

Troop 3 gains 24 morale on joining. At stage 4 its acceptance moves the story to stage 5. The starting site has already been surveyed, so the assigned prospecting task is paused.

## Orders

The low nibble of troop byte 3 identifies the occupation. Bit 4 pauses work. Command 117 selects mining (0) except for troop 3, which gets prospecting (1). Codes 4 and 8 select military and ecology work. The original ecology command is gated by bit 5 at DS:000A.

`16AD4` checks assignment eligibility, records the new interval start, clears accumulated counters and updates the skill history mask. `16A89` then asks the chief through event 10. Refusal restores the old job and skill history. Assignment changes are separate from economic work ticks.

## Movement

`troop_move` asks the chief through event 11, detaches a stationary troop from the site list and subtracts its equipment from the inventory. Troop 3 can queue three survey destinations at DS:11D3. After seven initial steps a march advances four steps per update, or eight with an ornithopter. The vector routine wraps longitude and selects the smaller axis using a rotating word. A comparison against the original at `18604` matched 600 random inputs.

Arrival restores the site inventory, assigns a free troop position and restarts work. A hostile location dispatches to `combat_arrive`. Survey completion dispatches the specialist to its next stop.

### Multi-stop prospecting

The dispatch map copies the three saved destination words at DS 11D3 into scratch space at 4718. Selecting a sietch appends a destination. Type 32 and above requires the liberation flag, bit 3 of site byte 10. A dotted line connects the stops, using the alternating pixel mask at 181C6. The native renderer approximates the DOS driver's clipping at the map seam.

The march prompt uses phrase 84 for a regular troop or 85 for prospectors. A regular troop has only Cancel at 212E. Clicking a site submits the order. The prospector menu at 2136 uses command 91 to continue selecting stops, 92 to clear the proposed route, 161 to accept it and 163 to cancel. The third selection confirms automatically. Pressing Enter with an empty route also allows one immediate destination. Only approval of the first stop needs a conversation. The copy at 18220 precedes the request. A stationary group skips leading stops at its current site.

### Marches and withdrawal

The native map cycles the selected site's stationary chiefs first and includes moving groups after the local list. The original 186FA scans the visible marker list. Command 88 redirects a march from its current coordinates. Rerouting an equipment run cancels its collection order. DS 1954 suspends advancement of the selected march and DS 46EF defers automatic survey departure during contact.

Before leaving, 16EBF restarts local suspended assignments. When a fighter withdraws, 184D8 counts the remaining groups after unlinking the fighter. An enemy presence with at most one active allied fighter triggers enemy victory. Departing for a friendly destination costs three morale points. The original branch at 184FA returns after unlinking if the destination is another contested village. The port continues that march without charging morale so the troop remains reachable.

## Verification

The troop test uses the supplied game files. It checks acceptance, refusal, new-chief selection, military refusal restoring mining, the specialist's stage condition and radius-two map coverage. A separate trace of the original 16-bit circle loop at `164B2` agreed with the translated stepping algorithm on mirrored scanline widths for radii 1 through 49.

The route test recruits the prospectors, submits two stops, contacts them en route and replaces their assignment with three stops. It follows them through the surveys and back home. Prepared order records cover equipment redirection, resuming suspended orders and retreat from a battle.

## IDA functions and shared entries

| Address | IDA name | Evidence |
| --- | --- | --- |
| `131F6` | `export_troop_variables` | Copies task, site, production, morale and skill fields to condition variables. |
| `1329D` | `read_troop_production` | Computes rounded mean and current yield. |
| `132C7` | `read_assignment_age` | Subtracts task start time and selects age text. |
| `13310` | `skill_text_id` | Converts a skill byte to text ID D1h plus high nibble. |
| `1644E` | `mark_allied_territory` | Sets 20h and prepares a circle of radius site byte 11. |
| `1646F` | `paint_territory_row` | Wraps projected cells, preserving territory type 10h. |
| `164B2` | `trace_territory_circle` | Emits mirrored spans using two integer loops. |
| `164EF` | `emit_territory_spans` | Calls the same span callback for two latitudes. |
| `166CE` | `recruit_troop` | Updates count, morale and the new waiting assignment. |
| `168EB` | `selected_troop_record` | Chooses a troop from the map or room selection. |
| `1693B` | `get_order_group` | Returns the low nibble divided by four. |
| `169B3` | `open_occupation_menu` | Chooses available commands by occupation and story flags. |
| `16A71` | `specialize_in_spice` | Uses task 1 for troop 3, zero otherwise. |
| `16A83` | `specialize_in_military` | Selects task 4. |
| `16A87` | `specialize_in_ecology` | Selects task 8. |
| `16A89` | `request_troop_order` | Runs event 10 and reverts on refusal. |
| `16AD4` | `assign_occupation` | Checks eligibility and records training category. |
| `16B25` | `reset_work_interval` | Sets start time and clears the two work counters. |
| `16F78` | `increase_charisma` | Raises morale when crossing a multiple of four. |
| `17BB9` | `ask_chief_about_order` | Refreshes troop context and checks a troop-chief reaction. |
| `16447` | `mark_enemy_territory` | Uses territory class 30h and the caller's radius. |
| `16515` | `mark_ecology` | Uses alternative site center and vegetation span callback. |
| `1653A` | `paint_ecology_row` | Clears spice at affected sites and rotates terrain pattern 44h. |
| `18064` | `open_troop_move_menu` | Opens a destination picker with a separate route for troop 3. |
| `180C8` | `clear_prospector_route` | Clears three pending route entries and their count. |
| `18256` | `append_prospector_stop` | Adds a destination pointer to the temporary route. |
| `182DA` | `validate_troop_move` | Tests event 11 against the proposed location. |
| `18308` | `advance_troop` | Advances four substeps, eight with an ornithopter. |
| `18347` | `pop_prospector_stop` | Shifts waypoints after arrival. |
| `18357` | `arrive_at_site` | Snaps coordinates and chooses arrival handling. |
| `183BC` | `finish_march` | Attaches troop, returns equipment and resumes its job. |
| `1848F` | `skip_current_stop` | Skips an already reached waypoint for a stationary prospector. |
| `184A6` | `depart_for_site` | Unlinks a stationary troop or redirects a march. |
| `1851F` | `append_location_troop` | Appends a troop and chooses a free position index. |
| `18604` | `troop_step_vector` | Compares wrapped longitudinal difference and latitude delta. |
