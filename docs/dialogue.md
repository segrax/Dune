# Dialogue interpreter

The C interpreter follows the CD executable's register-level flow. See [the room and menu notes](gameplay.md) for how a click reaches an actor callback. Address references are hexadecimal.

## Selecting a line

The sixteen named actor slots each own eight lists in DIALOGUE.HSQ. Normal conversation tries the first four in order. A list ends at FFFFh and each record is four bytes. The offsets below are relative to the record start.

| Byte | Meaning |
| --- | --- |
| 0 | Low nibble selects an action. Bit 7 records speech and bit 6 permits replay. |
| 1 | Low eight bits of a one-based condition ID. |
| 2 | High two bits extend the condition. Low two bits extend the phrase. Other bits control presentation and history. |
| 3 | Low eight bits of a one-based phrase ID. |

`dialogue_begin` sets the actor's two visit bits, records the actor pointer and initializes the cursor. `dialogue_next` returns the next eligible phrase, updates its spoken flag and executes the implemented action. It returns zero when no lines remain. A negative return indicates invalid script state. Keep the mutable data at DS:AA76 in save files. `dialogue_bootstrap` performs two silent scans of reminder group 135 on fresh startup. A loaded save already contains these flags.

The text bank switches at the start of group 48. For English, use PHRASE11.HSQ before the threshold and PHRASE12.HSQ after it. Voice numbering begins at one relative to the first nonempty list of the actor block. At startup Leto returns bank 1, phrases 1, 5 and 6. On the next conversation the opening phrase is skipped. Jessica starts at phrase 54 with voice number 5 because her first list starts at phrase 50.

## Evaluating conditions

`dialogue_condition` indexes CONDIT.HSQ by one-based ID. Operand types 01h and 02h read a byte or little-endian word using a one-byte DS offset. Types 80h and 81h carry immediate bytes and words. The expression terminator FFh must occur at an operator position. Operators in a clause are applied in order. A high-bit operator defers its operation until all clauses have been evaluated. The deferred operations then run in order on the clause values. Comparisons yield FFFFh for true and zero for false.

| Operator | Meaning |
| --- | --- |
| 00, 06 | Equal, unequal |
| 02, 04 | Unsigned less than, greater than |
| 08, 0A | Signed less than or equal, greater than or equal |
| 0C, 0E | Word addition, subtraction |
| 10, 12 | Bitwise AND, OR |

[The unit test](../tests/dialogue.c) checks state changes, one-time speech, voice numbering, early termination and the passage Jessica unlocks in room 2. [The campaign comparison](../tools/check_campaign.py) executes all 713 expressions in the supplied DOS interpreter at each of 1,262 native checkpoints. It compares the cursor and affected place on each list scan, then the book, dialogue status, stop flag and next cursor after the line action. The DOS check starts again from native state at each boundary.

Before each list, 194F3 refreshes actor flags and elapsed time since joining or leaving. Before stage 100 it also sets the infected place for speakers 0 through 8 when an outbreak is active. Speaker 16 has no actor record. These rules apply to the shared lists too.

At 194C3 the merchant restarts at group 104 with mask 20h after an end instruction or the fourth list. This permits another offer after a sale. The native scanner stops after a complete unsuccessful retry to avoid hanging on an invalid or empty script. The trade fixture verifies seven successive selections, including the offer after purchase, against the DOS dispatcher at 19472.

## Scope

`story_step` handles milestone callbacks. Actions 4, 5 and 10 use portrait gestures. Action 13 displays a location hint. The caller handles text sections, voice playback and portrait display. The comparison isolates selection and history writes. Rendering, timing, and the order of script actions relative to multi-page speech still need independent comparisons. See the [fidelity audit](fidelity.md).

## Function names

| Address | IDA name | Evidence |
| --- | --- | --- |
| `193DF` | `begin_dialogue` | Initializes visit flags, actor pointer and eight-list group. |
| `194F3` | `refresh_dialogue_variables` | Updates DS:16 elapsed time and DS:18 actor flags. |
| `196B5` | `evaluate_reminders` | Scans group 135 with speaker 16. |
| `19EFD` | `start_dialogue_voice` | Passes phrase identifier and actor to voice setup. |
| `19F31` | `select_dialogue_group` | Looks up a group relative to the actor block. |
| `19F40` | `prepare_dialogue_display` | Selects actor record and speech drawing bounds. |
| `19F8B` | `scan_special_dialogue` | Temporarily uses the 20h replay mask. |
| `19F9E` | `scan_dialogue_lines` | Tests conditions and loads the first eligible phrase. |
| `1A03F` | `finish_dialogue_line` | Dispatches action and advances cursor after text. |
| `1A1E8` | `end_dialogue_list` | Requests early termination of the current list. |
| `1A30B` | `read_condition_operand` | Decodes a state field or immediate. |
| `1A334` | `apply_condition_operator` | Reduces a pair of word operands via CS:A376. |
| `1A396` | `evaluate_condition` | Resolves one-based CONDIT.HSQ expressions. |
| `1A6CC` | `prepare_actor_voice` | Converts phrase number to actor-relative voice index. |
| `1A8BC` | `format_voice_filename` | Builds hexadecimal speech filename and room suffix. |
| `1B17A` | `update_hidden_reminders` | Temporarily suppresses text while checking reminders. |

## Shared entry labels

| Address | IDA name | Evidence |
| --- | --- | --- |
| `192F2` | `talk_to_leto` | Selects actor zero. |
| `192F7` | `talk_to_jessica` | Selects actor one. |
| `192FC` | `talk_to_hawat` | Selects actor two. |
| `19301` | `talk_to_idaho` | Selects actor three. |
| `19306` | `talk_to_gurney` | Selects actor four. |
| `1930B` | `talk_to_stilgar` | Selects actor five. |
| `19310` | `talk_to_kynes` | Selects actor six. |
| `19315` | `talk_to_chani` | Selects actor seven. |
| `193AA` | `open_conversation` | Selects the actor and initializes the portrait. |
| `19472` | `next_dialogue_line` | Tries successive lists until a line or group boundary. |
| `1A219` | `increment_story_stage` | Action 11 advances the stage once per line. |
| `1A235` | `advance_story_chapter` | Action 12 rounds the stage to the next multiple of four. |

## Chief reports

12E98 records a place in DS:47E6 and selects the two halves of its name
at DS:11ED and 11EF. 17C02 does this for the selected troop before
19719 scans group 122 with replay mask 20h. The report cursor at
DS:47BA wraps at the end of the group. Command 77 requests another
report. Command 60 expands the short job label, troop size and motivation.
The panel temporarily selects job text 36 through 47 and restores the
conversation form before reading a phrase. The panel position is a native
layout choice. The gameplay test in tests/travel.c checks that a remote
report uses the chief's location after a save and reload.


## Alternate recordings

For descriptor bit 10h, DOS 18944 chooses the first eligible command
or numeric substitution as a voice variant. If no field resolves it,
189DA draws a two-bit random value. 1A8FF combines that value with
the page number using bitwise OR. Replaying a recording reuses its
resolved suffix. A queued report must use its own script record even
when a different speaker has updated the dialogue state.

[The voice comparison](../tools/check_variant.py) checks command and
numeric selection plus 4,032 spoken pages in seven languages. The CD
has nine recordings for the Emperor’s PL00A line. The selected clip
depends on how many days the shipment is late.
