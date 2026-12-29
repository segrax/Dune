# Troops, map, portraits and text

The comparison with the local snapshot **prestagePass31** moves 50 routines from partial to translated. The [review ledger](review.tsv) records the DOS addresses, C functions and remaining differences. The [generated index](routines.tsv) lists call sites.

| Area | Translations | Changes |
| --- | ---: | --- |
| Troops and combat | 18 | 16603 and 1661D read the next link after the callback. Raids, garrison reveals, scouting, departure and arrival use the revised list and marker operations. 18461 refreshes an existing sprite on an order change. |
| Strategy map | 10 | 153F1 and 1542F update the inset locally. 158E4 trims polar rows. 15C03 uses the tick counter to dismiss instructions. 1C7D4 restores only the intersection with the damaged region. |
| Portraits | 10 | 198AF through 19901 handle erasure and phrase state. The drawing routines use one-based sprite lists, two clipping passes and separate report animation. |
| Text and dialogue | 7 | 188F1 expands dictionary references. 18944 copies control payloads and records the next section for 188D2. 19F82 selects the large dialogue font. 1B17A preserves the Book flags. 1CFB9 and 1D00F prepare voice bases and select phrase banks. |
| Book and waits | 5 | 1B1AF restores the arrow panel after two ten-tick poses. 1C9E8 polls input after the film update. 1B23F clears the prior phrase after page restoration. 1E387 and 1E3A0 have different zero-count behavior. |

## Verification

The Release game target built without warnings. The routine index reports 1,094 function starts and 1,094 manual entries. Totals are 332 matched, 489 translated, 220 partial and 53 platform. No new matches were claimed.

Tests, DOS comparisons and idle sweeps were paused for this batch. Review live marker timing, random draws and list mutation during raids first. Also check multi-page speech, portrait clipping and skipping a Book clip on its final frame. The native text interface removes control records after substitution. The port still uses retained portrait layers and native film audio. Battle redraw, dialogue action timing and pause polling remain partial.
