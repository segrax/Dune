# Palace mirror

The LOOK AT MIRROR command is 153 in the English COMMAND1.HSQ bank.
The dispatch entry at DS 21F0h points to 10EA6h. The original view is
available in palace room nine. Its menu at DS 20C2h contains commands
186, 180, 179, 187 and 157, in that order.

Draw sprites 0 and 1 from MIRROR.HSQ, then the reflected characters,
then sprite 2 for the frame. The high colour registers come from the
palace room sheet POR.HSQ. A companion flag at DS 0010h, bit 7, adds
Chani at y + 15 and shifts Paul 45 pixels to the right.

At 1917Ah, the clock multiplied by four contributes its high byte,
capped at eight. Doubling the result and adding one when DS 00F4h
is at least 16 selects one of eighteen zero-based PAUL.HSQ sequences.
The eyes become progressively bluer. 1996Ch skips 32 frames before
the first draw. The part stream uses zero as a frame delimiter and FFh
as the sequence terminator. Opcode 2 references the first part. Within
a part, sprite identifiers are one-based.

197AC presents the initial frame without consuming it. The first callback
repeats it after 16 timer ticks (80 ms). With Chani present 199BE swaps
the two contexts, advances her first and then advances Paul. Chani's first
strip uses the masked random stream. Each speaker subsequently makes
independent eight-frame selections using 19A7B. Both consume the same
random stream, so updates must run in order even during dropped frames.

The original preserves POR palette entries 0 through 15 and 240 through
255. MIRROR, CHAN and PAUL load only their own colour ranges. CHAN and
PAUL overlap at 32 through 45 and 54 through 61. Paul loads last. The
native renderer recomposes the reflection layers and panel, while DOS
copies only changed rectangles.

Run `python tools/check_mirror.py build/Release/mirror_test.exe` from
the repository root with Unicorn 2 installed. The comparison runs
10ED0 through 10EEE and calls 199BE with the original DNVGA blitters
and dirty rectangles. All 3,492 sampled frames matched for the 18
appearances, with and without Chani, from entry through 96 callbacks.
It checks the upper 137 rows above the HUD, all 256 VGA entries and the
masked random state. It excludes the room transition, panel artwork and
timer delivery. The native test separately verifies palace palette
preservation across single and paired animation.

| IDA address | Name |
| --- | --- |
| 109C7 | position_cutscene_portrait |
| 10EA6 | enter_palace_mirror |
| 10EB9 | leave_palace_mirror |
| 10ED0 | draw_palace_mirror |
| 10F08 | draw_mirror_portraits |
| 191A0 | load_portrait_animation |
| 1978E | present_actor_portrait |
| 19908 | start_portrait_sequence |
| 1994F | choose_portrait_sequence |
| 1996C | seek_portrait_midpoint |
| 1998E | swap_mirror_portrait_state |
| 199BE | tick_portrait_pair |
| 199DA | advance_portrait_sequence |
| 19BEE | expand_portrait_frame |
| 19D16 | draw_portrait_parts |
