# Pass 32 verification

Follow-up results are in [pass 33](pass33-tests.md).

The full MSVC Release build linked all targets with zero warnings after the two build repairs below. The 1,094 routine entries and generated tables passed their consistency checks.

| Gate | Result |
| --- | --- |
| CTest, four workers | 41 passed, 16 failed, 0 skipped |
| Serial rerun of the failures | All 16 failed again |
| check_dos | Exit 1 at pointer_test --trace |
| Individual check scripts | 42 passed, 12 failed out of 54 |
| Idle sweep | All 10 runs failed |

The [translation review](pass32-review.md) records the earlier source review. The results below supersede its deferred test entries. The translation count does not establish runtime equivalence.

## Build repairs

- Added successful probe and allocation stubs to the existing fake audio driver in tests/window_audio.c. The test binary had two unresolved externals.
- Mapped sky_fade_mode at DS 22E3 in src/ds_layout.h, using the final byte of reserved_22c9. Regenerated startup.c and dos_image.c from the supplied executable. The initial value is 1.
- Test assertions, campaign routes and expected totals are unchanged. The pre-test snapshot is in build/scratch/pretests32.

## Idle sweep

| Idle passes | Direct campaign | Window campaign |
| ---: | --- | --- |
| 0 | Failed at stage 21 | Failed at input 295, stage 53 |
| 13 | Failed at stage 21 | Failed at input 280, stage 49 |
| 34 | Failed at stage 21 | Failed at input 297, stage 53 |
| 42 | Failed at stage 21 | Failed at input 297, stage 53 |
| 55 | Failed at stage 21 | Failed at input 295, stage 53 |

All direct runs stopped at the answer handler assertion on line 305, step 6 toward stage 28. All window runs stopped at line 521, step 11 toward stage 56, with the dialogue still active and defeat zero. The supplied baseline reported only the direct 34-pass case failing. No fresh baseline run was made.

## CTest failures

| Test | First diagnostic |
| --- | --- |
| timegame | Failed at line 219: !game_time() && !draws && runtime.message_time == 123 |
| travel | Failed line 248 !world.event && !world.flight_panel_lock && session.phrase==(0x800&#124;107) flight=5 room=21 site=255 phase=0 |
| troops | Failed at line 60: !troop_move(3, 12, &line) |
| pointer | No diagnostic printed |
| transmission | line 42 !world.location_message_count && transmission_voice()==0x2a |
| story | Failed at line 210: world.final_assault_stage == 6 && !world.sites[2].first_troop |
| slots | Failed at line 79: slot_label(1, label, sizeof label) && !strcmp(label, "Log 1: DAY  2 / 12.00 a.m.") |
| events | Failed film_frame(239,NULL)==24 && film_frame(240,NULL)==0 at 186 |
| battle | Battle failed at 97 |
| intro | No diagnostic printed |
| window_audio | 240: world.panel_frame==(setting ? 0 : 10) (flight 0, queued 9) |
| campaign | 305: call_near(NEAR_ACCEPT,1)==DISPATCH_ANSWER+1 failed at stage 21, site 1, room 4, flight 0, speaker 3 |
| sunset | 305: call_near(NEAR_ACCEPT,1)==DISPATCH_ANSWER+1 failed at stage 21, site 1, room 4, flight 0, speaker 3 |
| window | No diagnostic printed |
| window_campaign | 521: !play_speaking() && !session.defeat at input 295, stage 53, site 1 room 8, flight 0, menu 159 0 0 0 0 defeat 0 |

## Individual DOS checks

Each command in the CMake target was run separately from the project root with the Release executables so an early failure could not hide later results. The generated table command is counted separately. A failed probe or truncated trace can prevent a comparison from completing.

| Script | Exit | Last diagnostic or result |
| --- | ---: | --- |
| check_queue.py | 0 | Matched 352 queues, 704 speaker searches and all 42 queue bytes after each operation |
| check_cursor.py | 0 | Matched 8192 DOS pointer samples across 256 trajectories |
| check_joystick.py | 0 | Matched 210 joystick samples against CD 1EA32, 1DD10 and 1DCE0 |
| check_pointer.py | 1 | subprocess.CalledProcessError: Command '['D:\\Projects\\Dune\\build\\Release\\pointer_test.exe', '--trace']' returned non-zero exit status 1. |
| check_credits.py | 0 | Matched 6,646 DOS credits deadlines and both viewport paths, including timer wrap |
| check_menu_motion.py | 0 | Matched 140 menu HUD frames in seven languages and 122 ticks per transition |
| check_book.py | 1 | ValueError: language 1, page 1, 3612 differences, first at 67,14 DOS=91 C=97 |
| check_console.py | 0 | Matched 83 COMM pages, palettes, anchors and RNG states |
| check_scene_fade.py | 0 | Matched 28 story scene menus including blink phases in all seven languages |
| check_shipment.py | 0 | Matched 512 DOS quotes, choices, shipment deductions, responses and deadline checks |
| check_movie_clock.py | 1 | ValueError: panel clock mismatch: DOS {'13 4 262 0 10', '13 5 270 0 10', '13 2 246 0 10', '13 8 294 0 10', '13 10 310 0 10', '13 6 278 0 10', '13 7 286 0 10', '13 9 302 0 10', '13 3 254 0 10 |
| check_zoom.py | 0 | Matched 336 portrait zoom views, both idle sequences and the Chani opening |
| check_variant.py | 0 | Matched 26720 command and 16640 numeric selectors, 4032 spoken pages including 1710 RNG draws and nine PL00A recordings |
| check_ship_sequence.py | 0 | Matched 988 shipment frames with palettes, RNG states and audio cues |
| check_wait.py | 1 | ValueError: Wait 0 DOS [65420, 10, 64, 321, 1, 9, 0] C [65420, 10, 64, 321, 1, 8, 0, 9, 0] |
| check_story.py | 0 | 833 story comparisons matched (world, history, dialogue and queued scene) |
| check_sprite.py | 0 | Matched 1356 DOS clipped sprites and 788 scaled and flipped sprites |
| check_victory.py | 0 | Matched 565 rounds including 138 remote defenses, 157 captures, 148 losses and 16 palace assaults |
| check_panel.py | 0 | Matched 11 DOS centrepiece poses, 30 panel refreshes, 112 map transition pages and palettes, 39 companion frames and timer states, and 30 button sequences |
| check_arrival.py | 0 | Matched 1,680 DOS site arrivals including character placement and random draws |
| check_economy.py | 0 | Matched 2,048 DOS mining updates including depletion, stock, remainder and random draws |
| check_pause.py | 0 | Matched 7 CD pause notices against 1DE7B |
| check_hud.py | 0 | Matched 18 DOS map, book and globe HUDs including panel records |
| check_ripple.py | 1 | subprocess.CalledProcessError: Command '[WindowsPath('D:/Projects/Dune/build/Release/ripple_probe.exe')]' returned non-zero exit status 1. |
| check_clock.py | 0 | Matched 1,008 CD clock panels in seven languages and 16 inset clipping cases |
| check_room.py | 0 | Matched all 95 SAL polygons against CD 13BE9 and DNVGA 38E9 |
| check_movement.py | 0 | Matched 5,888 DOS room cast layouts |
| check_text.py | 0 | Command phrases with codes 1, 6 and 8: 1: 0, 6: 0, 8: 0 |
| check_campaign.py | 1 | ValueError: Incomplete campaign, 187 actions, 618 scans, 48 groups, 190 lines, 186 completions, stage 21 |
| check_dos.py | 0 | 512 DOS actor menu states matched, including repeat and captive commands |
| check_portrait.py | 0 | 510 merchant gesture frames with gesture and random states matched |
| check_caption.py | 1 | ValueError: subtitle 1 18F28: DOS 3c2210001000010000004600200110000100100001000000000000000000800000008000, native 3c2210001000010000004600200110000b00100001000000000000000000800000008000 |
| check_travel.py | 0 | Matched 16800 exterior states, including 280 parked and 504 active |
| check_actors.py | 0 | Matched 320,000 room positions and 64,000 conversation hover positions |
| check_hover.py | 0 | Matched 1D397 and 1D50F in 10 cases at 40742 pointer positions (742 with the rows compared byte for byte), 2304 redraws, 46 case/row states |
| check_harvester.py | 0 | Matched 451 parked and operating harvester pages against DNVGA |
| check_cockpit.py | 0 | Matched 56 DOS flight HUDs and 448 pointer positions across seven languages |
| check_ride.py | 1 | ValueError: inset path 1 step 47 at 305,31: DOS 7, native 15 |
| check_speech.py | 0 | 65 DOS portrait alignments matched across all eight offsets |
| check_attack.py | 0 | Matched 400 frames and sky palettes, seed 1, cycle 33159 |
| check_map.py | 1 | ValueError: vegetation (0,0) (86,1) DOS 163 native 0 |
| check_globe_zoom.py | 0 | Matched 710 DOS globe zoom frames with one timer tick per VGA pass |
| check_results.py | 1 | ValueError: lang 1 case 0 tick 0, page or DAC byte 1945 DOS 240 C 253 |
| check_reports.py | 1 | ValueError: not enough values to unpack (expected 2, got 0) |
| check_music.py | 0 | Matched DOS music controls {'menu': 16, 'scene': 4096, 'gap': 4096, 'shuffle': 128} |
| check_mirror.py | 0 | 1746 scene pair frames matched: upper 152 rows, VGA palette and masked RNG |
| check_location.py | 0 | Matched 560 walking pages and palettes, 56 sheets, 70 active and 140 idle harvesters |
| check_transition.py | 0 | Matched 1917 DNVGA transition pages and palettes |
| check_prologue.py | 1 | subprocess.CalledProcessError: Command '[WindowsPath('D:/Projects/Dune/build/Release/intro_test.exe'), '--dos']' returned non-zero exit status 1. |
| check_mixer.py | 0 | 3,840 gain ticks matched each of DNADP and DNMID |
| check_start.py | 0 | Matched 256 start locations against CD 108F0, including every montage and credit room |
| check_globe_pick.py | 0 | Matched 14 DOS results panel slides with controlled backdrops |
| check_archive.py | 0 | archive index matches DOS: 2523 entries, 3546 lookups, 2 refreshes |
| check_hnm.py | 0 | Matched 14701 HNM pages and palettes across 36 descriptors |

Local logs are in build/scratch/gates32. The individual script logs use the script name with a .log extension.
