# Story progression

The story byte at DS:002A and the final assault counter at DS:00C2 are independent. `story_step` follows the milestone jump table at CS:11E7. The table begins at stage 4. Action 11 calls the stage 1 handler at 1100B directly. The dialogue interpreter's action 11 increments the byte once for a previously unheard line. Action 12 advances to the next multiple of four. Action 14 increments the assault counter. The bytecode for automatically staged scenes is stored in the original executable and starts at CS:128F. The room and speech controllers pass DS:477A to the scene player.

## Campaign test

`tests/campaign.c` starts a new game with the original files and seed 42. It follows `tests/journey.inc` through the command menu, movement, conversation, travel and timing APIs. The Windows keyboard and mouse test uses the same route. Each route checks stage values without writing the game state. WAIT uses the options menu to advance to evening or morning. PHASES+n waits for n consecutive timer expiries. Flight headings are clockwise, with north at zero and east at 64.

| Stage | Test milestone |
| ---: | --- |
| 2 | Talk to Gurney, recruit two Fremen groups and report to Leto. |
| 5 | Fly east with Gurney to find the stillsuit maker and recruit the prospectors. |
| 8–13 | Take Jessica through the hidden door and find communications. |
| 16–20 | Find the harvesters, read the Emperor's message, stockpile spice and meet Harah. |
| 21–37 | Wait alone outside, follow Duncan to communications, find Gurney and bring Hawat to the trap. |
| 40–48 | Get Harah's directions to Stilgar, return to Leto and leave Gurney with a military group. |
| 50–60 | Read the threats, learn Leto's intentions and negotiate with a village merchant. |
| 64–72 | Return Harah, meet Chani, leave Stilgar behind and watch the sunset. |
| 76–85 | Recruit two more groups, learn to ride a worm and find the greenhouse. |
| 92–104 | Meet Kynes, handle the next shipment, find the outbreak, leave Chani to cure it, contact a recovered chief and rescue her at the fort. |
| 104 | Capture forts 6, 42 and 41, drink the Water of Life and check Jessica's explanation and worldwide contact range. |
| 104 | Prospect new spice fields, supply the Emperor and capture the other 18 forts. |
| 104, assault 1–5 | Gather Stilgar, Chani, Hawat, Jessica and Gurney at site 3. Equip military groups with atomics and assemble them at sites 3 and 4 before the council. |
| 104, assault 6–8 | Accept Stilgar's proposal, dispatch the army and wait for the palace shield to fall. |
| 200 | Ride to Arrakeen, enter the palace and play the throne room sequence and all 16 credit slides. |

The scenario exercises one deterministic route. During the military campaign the story byte stays at 104. The route checks the separate assault counter, converted settlements and captured forts. The same battle can turn out differently if the number or order of random draws changes. The three random streams in `init.c` matter when replaying the second half of the campaign. The story and assault unit tests also exercise individual milestones.

The seed 42 route waits 14 times while mining before recruiting Harah.
At communications, the party waits for a demand if necessary, reads
through newer warnings and asks Duncan to ship. When Duncan has returned
to his office, Paul goes there, agrees the amount, then takes him to the
transmitter and retrieves any displaced companion. Both tests check the
exact stock deduction on returning to room 8. Harah's room can differ
between runs because map focus and room selection share a random stream.
The route checks her location before choosing a door. After
capturing site 9 the party returns to the palace to make the next payment
before directing the attack on site 7 remotely.

The detachment sent to site 36 finishes its attack before Paul arrives.
Both tests check that the fort is captured and combat has ended. At site
38 the two groups from site 36 leave four phases after the first wave
from site 33. At site 7 the fourth module goes to a chief and subsequent
equipment visits verify that all four modules are in use. Each transfer
checks the changed gear bit.

The route uses fixed delays chosen for this seed. A PHASES action advances
the world clock. A POLLS action waits for input polls, which can surface
reports and advance the random streams. Windows input resets the reminder
timer, so the first window poll waits for the report threshold. The two
replays exercise the same decisions with different elapsed times.

After taking site 4, four groups join the three still at site 7. Each dispatch checks the troop record against the chosen
destination. The initial seven steps can complete short marches immediately.
The enemy recaptures site 38 during the northern offensive. The replay
checks this reversal. Paul rides to 38 for the battle before convening
the council at site 3. Hawat
requires 1,000 fighters in military units equipped with atomics across
sites 3, 4 and 5. The launch dispatches at most seven qualifying units.

After a Release build, run `ctest --test-dir build -C Release -R "^(campaign|window_campaign)$" --output-on-failure`.
The Windows run recorded 1,392 actions, 832 spoken pages, seven sightings
and 16 credits before returning to the title. This exercises the native
input paths. A complete DOS playthrough with the same timing remains
unverified.

The credits test samples all 13 cast portraits every 80 ms after the fade.
Each portrait must move while the caption stays intact. At 109D0 the DOS
game sets the word count to 30, then overrides it to one for Paul at 1096A.
At 116EC it finishes the current eight-frame group before changing slides.
The tests compare movie timing separately. They do not establish the exact
portrait poses or the elapsed time spent aligning them.

The campaign buys one item, reads both pages of the reply and leaves.
The merchant offers more goods if Paul continues. Leaving after only one
page changes the random stream used later in this route. The separate
trade test checks the next offer. The DOS dialogue comparison uses 1,262
top-level actions from the shared route. The Windows count includes
nested commands, such as moving between rooms to dispatch a shipment.

On the final treatment tick, 11F0D calls the abduction handler directly.
Entering through the generic milestone handler would add a spurious
reminder to the book. The story comparison checks the entire recorded
history and the script flags across the treatment sequence.

## Sunset with Chani

The dialogue reads the outdoor harvester flag at DS:00F6. The
`sunset` test follows the campaign to site 27 and talks to Chani
one step outside. With the machinery in view, talking before and
after the evening wait leaves the story at 69. Both full campaigns
walk two more steps south, verify the flag clears and reach stage 72.
The return journey covers the same two extra steps going north.

## Discovery and movement

The search at 140F9 scans a nine by nine rectangle of world-map cells for hidden sites with a story threshold at most the current stage. The companion mask at DS:0010 must be nonzero. The original excludes bearings more than 96 units from the heading on one side and 96 or more on the other. The site with word 0603h triggers stage 16. Each eligible sighting sets a new destination at 1416B before the next cell is tested. Exploration continues until a sighting, arrival or change of course. The forward landmark display at 141E1 remains separate.

Military order 95 uses the nearest hidden fort at DS:00E4. A distance of 30 or more at DS:00E2 disables the order. The scout uses chief event 11 for destination approval. On arrival it exposes the fort to ordinary movement orders.

## Disease and final assault

The daily event at 11E43 starts three days after stage 92. It counts work bytes below eight at each eligible site and picks the first maximum. Disease sets word bit 0400h and pauses work. Leaving Chani at an infected site advances treatment by 16. Each time phase without her present adds eight. When this wraps she cures the troops and, after the last site, disappears. Talking to a recovered chief at stage 96 starts the search at 11F13.

At assault phase four, talking to Hawat checks military groups bearing atomics at the three forts surrounding the palace. The original sums their size bytes and advances at 1000. Stilgar's action nine dispatches up to seven eligible groups to the palace. Combat updates phase seven. Entering room 3002h starts the final sequence at CS:128F.

## IDA evidence

| Address | IDA name | Evidence |
| --- | --- | --- |
| `111CB` | `abduct_chani` | Sets stage 96 and sends Chani to palace room two. |
| `11243` | `check_assault_strength` | Advances Hawat's plan after 1000 strength units. |
| `11258` | `visit_assault_forts` | Visits three sites starting at DS:0138. |
| `11269` | `count_atomic_troops` | Accumulates byte 26 of task four units with equipment bit 4. |
| `11D9F` | `update_chani_treatment` | Suppresses treatment when Chani is present. |
| `11E01` | `check_chani_assignment` | Tests stage 93, actor number, room and disease. |
| `11E24` | `site_has_disease` | Checks troop word 18 for bit 0400h. |
| `11E43` | `start_epidemic` | Selects the busiest eligible location after the three day delay. |
| `11EA1` | `count_exposed_troops` | Adds carry from comparing task with 8. |
| `11EA9` | `infect_troop` | Sets disease bit 0400h and blocks work. |
| `11EB1` | `cure_troop` | Replaces disease bit with 0800h. |
| `11EBE` | `ask_about_chani` | Talking to a recovered chief advances to stage 100. |
| `11EDA` | `advance_treatment` | Adds eight to healing time and cures on byte wrap. |
| `11F13` | `hide_chani_at_fort` | Searches enemy positions and queues transmission 2B0Ah. |
| `12CCF` | `drink_water_of_life` | Tests reply and charisma, with loss code three on failure. |
| `12D2C` | `launch_final_assault` | Dispatches up to seven troops to DS:011C. |
| `12D62` | `collect_assault_troops` | Records eligible troop offsets in a temporary array. |
| `140F9` | `scan_visible_sites` | Searches nine rows of nine cells when travelling with a companion. |
| `141E1` | `scan_forward_site` | Checks eight forward samples and relative bearing. |
| `15082` | `count_fighter` | Counts enemies and active allied attackers. |
| `15098` | `count_battle_troops` | Runs the siege counter over each local unit. |
| `15D36` | `is_occupied_fort` | Carry set for type below 28h or captured fort. |
| `1661D` | `visit_enlisted_troops` | Invokes callback for local task bytes below 80h. |
| `16C46` | `check_gurney_training` | Tests occupancy of Gurney's site to trigger stage 48. |
| `1B53B` | `sample_world_row` | Reads wrapped tile bytes and their offsets. |
| `1B56C` | `sample_world_rectangle` | Builds a search buffer of tile triples at DS:9E68. |
