# Communications room and imperial spice

## Message lists

Room 8 at the palace checks the queue at 12F58. Command 215 opens unread
transmissions and 216 opens the archive. DS 1179h contains ten words, oldest
first. The low six bits identify the speaker, bit 7 marks a read message and
the high byte selects a scripted event. 12841 scans backward, so callers of
`message_actor` and `message_open` use a zero-based index in newest-first
order. Reading a message leaves its contents in the buffer. An archived
message can be replayed without decrementing the unread count.

1290B puts the selector in DS 0024h and calls actor event list 4. The C
implementation returns a `DialogueLine` for the existing voice, portrait and
caption handlers. Emperor messages 2 and 3 set the acknowledged bit at BFh.
Closing message 12 sets the failure state at 46D9h. The separate four-byte
notification list at 1191h is filtered by 12A7F to remove reminders with
event ID 1 when the communications menu opens.

[Console playback](../src/transmission.c) starts prompt 2Ah or 2Bh and
runs 20 signal frames at nine ticks each. Selecting a sender plays
the sender announcement alongside 13 connection frames. Both sequences
wait for the outstanding sample. Transition 08h reveals the sender.
Closing the message reverses the transition and runs five disconnect
frames. The random draws in each signal update affect later battles.

## Location reports

On entry 13520 asks the actor for a scripted reaction. If none is ready,
12AAF finds the first queued report from that actor. For a chief the
location must match as well. 12B00 temporarily switches the location
used by the dialogue script. A report can therefore start as soon as
the player walks in, before the timed notification below.

12B2A checks for queued reports after stage 20. The oldest entry at
1191h holds an event byte, a speaker byte and a location offset. 12AD8
tests for a local speaker. After 50 ticks local reports and battles can
interrupt, while ordinary remote reports wait 450 ticks. At 50 and 250
ticks 12B90 requests DNVGA transitions 28h and 26h. These pixelate the
upper 152 lines while leaving the palette intact. File offsets 2E9Fh
and 2E87h select four 36-tick passes each. The first signal uses 2 by 2
blocks and the second switches to 4 by 4 for its middle two passes.
The native renderer samples the current room on each repaint. DOS
blocks on each transition and samples a saved room.

12BD2 and 12C20 consume the record and prepare the location summary.
The troop portrait comes from that location, with troop 3 used for the
prospector report. Local speakers use the room or exterior. 12C9A uses
VIS for remote reports. 196D8 selects the shared actor 16 dialogue list
with the event as selector, while the actual speaker supplies the face
and voice. [Action 13](map.md#dialogue-action-13) can also display the
location and queue its name. Closing a report restores the previous
location summary and restarts the delay. Tests cover the stage boundary,
queue order, local and remote delivery, battle and prospector reports.
The [DOS map comparison](map.md#dos-comparison) also checks the signal.

## First demand and deadline

At 12BA1 the game checks story stage 20, no companions, exterior position
and at least 1,000 timer ticks of inactivity. 11071 advances to stage 21,
updates the cast, sets the initial simulation day at 118Dh and issues a
demand. 120D2 uses the current request count and a masked random number.
The phase-3 handler at 120A4 sends warnings on overdue days. The number
of warnings depends on the previous shipment ratio. Phase 8 can queue a
reminder. The native polling function relies on the host to maintain the
last-input tick at DC5Ah.

## Shipment

122B1 builds four amounts at B4h through BAh. Stock below the demand offers
all, half plus a quarter, half and a quarter. The two shifts truncate
independently. At higher stock levels the choices include the target,
the whole stock and up to twice the target. 124EE records the selected
amount at C0h and sets 1158h to FFFFh. 135C8 checks room 8 and actor 3
before committing it. 12566 debits A0h, increments daily shipments at
1172h and computes the payment ratio in units of 1/128. A second short
payment can set reputation to zero. The next deadline advances from the
previous deadline by four to seven days plus a masked random value.

The test covers opening, replaying and deduplicating real dialogue,
checking the room and sender, deferred payment, the next request and
overdue failure. Merchant negotiation and payment are covered by
[the trade tests](trade.md). Shipment animation is separate from accounting.

The [playback comparison](../tools/check_ship_sequence.py) enters DOS at
125DD with prepared room views. It checks the console, display link,
space pan, launch and return through disconnect. The native test also
exercises a delayed timer, input during holds and an outstanding voice.
This comparison isolates the animation from room composition and
physical audio playback.
