# Panels, map and messages, 28 December 2026

This batch follows [the clock and flight review](clock-flight-review.md). Three agents worked in separate copies on the HUD, strategy map and transmissions. I worked on the Book, palace mirror and plan, pause counter, mixer, and screen transfers. Each copy was merged against the same starting snapshot.

## Changes and DOS evidence

| Area | Implementation | DOS behaviour |
|---|---|---|
| Panel movement | play.c advance_panel_animation, rewind_panel, retract_panel_over_saved_strip, dialogue.c scan_dialogue | 117E6 checks flight before each eight-tick step. 11803 uses the compact saved strip when captions are off at 19FEC. 1181E rewinds in the film, dialogue and travel paths. |
| Screen updates | panel.c present_view_rect, present_screen_rectangle, present_bounds_with_panel, present_bounds, events.c play_hnm_with_panel_callback | 1C4DD checks cursor height. 1C4F0 reads the rectangle and 1C4FB checks its intersection with the centrepiece. 1C51E rejects empty spans and suppresses transfers while the mixer owns the front page. Movie delta frames retain a clean decode buffer. |
| Backdrops | panel.c restore_clip_from_backdrop, restore_rectangle_from_backdrop, copy_to_back, map.c invalidate_sprite_rectangle, battle.c paint, flight.c navigation, globe.c publish | 1C443 selects the clip, 1C446 selects the backdrop and 1C46F joins at 1C449 with a separate scratch source. 1B999 presents the globe clip through 1C4ED before the player flag. |
| Strategy map | map.c draw_visible_map_locations, find_nearest_map_sietch, project_troop_marker, find_troop_sprite | 15DCE uses six-byte A5C0 entries for detail and overview. 15E6B and 15E6D distinguish view and site type limits. 168A4 and 16917 filter the marker records. 15B8D separates sprite and damage clips. |
| Book and mirror | play.c suspend_view_for_map_or_book, open_book, close_book, play_mirror, return_from_palace_mirror, visions.c draw_book_transition | 118BA stops the active view before rewinding. 1AEDE sets C6 before pausing and showing the cover. 1B18B starts a fade before clearing the Book state. 10EA6 rewinds the panel before transition 4. 10EB9 restores the location through 1189A and repeats 12DB1. |
| Palace plan | play.c open_palace_plan and close_palace_plan, hud.c hud_view_effect | 118EE checks the menu and room before opening. 119FC restores rectangle 143C at 11A03 before the reverse effect and handler reset. |
| Clock and mixer | timegame.c pause_game_time and reset_game_pause, mixer.c draw_volume_sliders, play.c close_options, win32.c play_voice_test | 1B2B9 increments the pause byte. 1B2B3 releases one level and 1B2BE clears all levels. 1A502 enables the handle before 1A4C6 checks device capabilities. 1A541 restores the room through 1C4F0. 1A553 waits for the voice or the 1ABA9 timeout. |
| Transmissions | messages.c message_select and message_hide_sender, transmission.c play_read and transmission_tick, play.c play_message_line | 12851 clears reminders after the signal. 12931–12951 apply the read and Emperor flags before connection. 1295C reuses the same sender. 128E8 checks defeat before the sender test and 129B8–129BE commit the event after disconnect. |

## Review status

Release target dune compiled and linked with zero warnings. The routine index regenerated with 1,094 function starts and 1,094 manual entries. Tests, DOS comparisons and the idle sweep remained paused.

The [ledger](review.tsv) now has 270 partial, 439 translated, 332 matched and 53 platform entries. The 27 entries moved from partial to translated are 10EA6, 10EB9, 117E6, 11803, 118BA, 118EE, 15B8D, 15B96, 15B99, 15DCE, 15E6B, 162F2, 1686E, 16917, 1A3F0, 1A502, 1A541, 1A553, 1AEDE, 1B18B, 1B2B9, 1C443, 1C446, 1C4DD, 1C4F0, 1C4FB, 1C51E. The expanded 1181E rewind path moved from matched to translated pending comparison.

The new waits can change campaign timing. Live cursor visibility, audio timing, map hit detection, and film and panel composition remain unverified. Transmission chaining and room restoration still have incomplete paths. Map activity is inferred from draw order, and the cockpit still draws directly to the displayed page.
