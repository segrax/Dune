# Book and film replay

The CD sequences are attached to Book pages. The routine at 1A05E records an unspoken row only if its phrase descriptor has a topic in bits 2 or 3. Each history word packs the actor number into the upper five bits and the relative dialogue record index into the lower eleven. Actor 16 is the hidden narrator. The two calls during dialogue bootstrap create the first two pages.

The DOS program reuses CS 00AA through 014B as a zero-terminated list with an end pointer at DS 11BD. This list is already part of the original save layout. The port stores it in story_history and limits it to 80 words plus the terminator. Filtering uses 1B147 and the commands 227 through 231. The page renderer tiles the BOOK parchment, centres the speaker heading and phrase, and uses BOOK sprites 5 through 13 for illuminated initials. [The DOS comparison](../tools/check_book.py) checks 26 history entries in each of seven languages, including the replay icons, decorative letters, page border and palette. The Windows player uses the control rectangles from 1E1A, including the two small page buttons inside the larger exit area.

The Book opens with a panel rewind and a 34h dissolve. Turning a page shows ICONES sprites 10 and 11 for ten ticks each before transition 0Eh. The [VGA comparison](../tools/check_transition.py) checks all 58 fold frames in each direction, including the overlapping strip copies that remove the raised panel from the underside. New input can interrupt the animation. Entering and leaving a replay uses separate 34h dissolves.

| IDA address | Operation |
| --- | --- |
| 1AEDE, 1AF00, 1AF26, 1AF43 | Enter, filter and draw the cover |
| 1AF58, 1AF60, 1AF68, 1AF70 | All topics, Paul, spice and Fremen |
| 1B039, 1B126 | Resolve a record to its speaker heading, phrase and topic |
| 1B254 | Match one of twelve exact history words at DS 2426 |
| 1B1EE, 1B236, 1B23F | Play a clip and return to its page |
| 1B270 | Append ten extra movie keys under an original input combination |
| 109F5, 10A16, 10A23, 10A3E | Start, poll, present and stop the credits on the last page |

The twelve entries point to HNM descriptors 25 through 36, in order IRULAN and SEQ A, L, M, P, G, J, K, I, D, N, R. B and Q exist on the CD but do not appear in this dispatch table. The original Book calls start_hnm directly and skips the timed IRULAN captions used by the introductory sequence. No additional subtitle resource was identified on this path. DNVGA places a sample at every other column and scanline. The SD audio chunks set the frame clock. SEQR is silent and uses the descriptor delay.

The five command pairs start at DS:2034. 1AF00 marks topics without any matching entries disabled with bit 14. 1AFB1 sets bit 15 on the selected topic. The highlight remains when turning a page. Advancing beyond the last matching entry starts CREDITS.HNM within the 320 by 152 viewport. The controls below it stay active. Selecting a topic or moving back stops playback. The credits have no replay icon.

The opening calls 10A16 directly after transition 3A. In the Book, 109F5 schedules it as a timer callback. Both use the seven-tick period in HNM descriptor 20. The first update after the blocking fade is due immediately during the opening. The Book waits 35 ms from the first frame. The native player catches up to elapsed time if Windows delays delivery.

`python tools/check_credits.py` runs the original callback, buffer selection and clock routines at 6,646 frame deadlines across both paths. It checks the last tick before each deadline, including wraparound, with data readiness, frame writes, display transfers and the cursor replaced by test fixtures. The Book test also checks that the panel is preserved and that leaving the last page cancels the movie.

Ctrl+V appends the ten extra movie keys once per process when the history has room. DOS 1D820 checks scan code 2Fh while key 1Dh is held. The native test invokes the same append routine. It decodes every replay to completion, checks the presence or absence of PCM and verifies that page selection survives playback.
