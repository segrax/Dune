# DOS routine review, pass 32

The starting snapshot in `build/scratch/prestagePass32` had 220 partial entries. This pass moved 220 of those to translated. No partial entries remain. The 82 changed source and header files include shared declarations and callers.

| Review category | Before | After |
| --- | ---: | ---: |
| matched | 332 | 332 |
| translated | 489 | 709 |
| partial | 220 | 0 |
| platform | 53 | 53 |

Translated indicates source review against the supplied DOS code. No new matching claim was made. The existing matched entries describe earlier comparisons. Changes to shared code may affect them.

## What to review first

- **Startup and dispatch.** 10000, 10083, 10086 and 11860 set up the first view, its panel and the transition to play. 1D815, 1DD63, 1DDB0 and 1E353 distinguish event passes, skip polls and delay loops. A Windows paint can combine several timed steps.
- **Travel.** 11B23 reads the live display flags. 142D9 and 14703 handle the map shortcut and the picker. 14795 and 147FB preserve the farewell and the launch sequence. 14821 presents each aircraft pose before the sky step. 14913, 1491C and 14937 start the ride and release its loop after checking input. Check map departures, reroutes, early skips and late frames with audio enabled.
- **Strategy and the clock.** Review the interaction between timed reports, troop movement, combat and map transitions. The order of callbacks and random draws can change later campaign events. At 12B00 a missing saved summary retains the substitution fields to avoid treating a null offset as a site.
- **Dialogue and sound.** Review caption restoration, line continuation and the special voice callback. 1AB92 uses the same completion check during modal waits and timer dispatch. WinMM owns playback buffers. The DOS sample and timer units drive the native scheduling.
- **Movies and presentation.** 1C085 selects the shared scratch page. 1C412 captures the backdrop. 1C8FB presents view changes before polling music. 1CE07 resets both loop markers. 1CE4B sets the read-ahead limit for the approach. Check ring wrap, direct flight seeks, title handoff and the last frame of each clip.

## Native timing and data assumptions

Speech calibration at 1A87E uses the final sample of FREQ.HSQ on the 22,050 Hz mixer clock, excluding device latency. At 1CA60 the host serializes refill and presentation around a pending decoded frame. This differs from hardware interrupt masking. The intro uses bounded waits for a stalled sound driver. At 19F9E the nonempty phrase branch is implemented, though the only other observed writes to 47BC were in the book routines.

## Verification

| Gate | Result |
| --- | --- |
| MSVC Release game target | Release dune.exe linked with zero warnings |
| Routine ledger | 1,094 function starts and 1,094 manual entries |
| Full build, CTest, check_dos, generated table comparison | Not run while tests are paused |
| Runtime and DOS comparison | Not run while tests are paused |

| Idle passes | campaign_test | window_campaign_test |
| ---: | --- | --- |
| 0 | Not run | Not run |
| 13 | Not run | Not run |
| 34 | Not run | Not run |
| 42 | Not run | Not run |
| 55 | Not run | Not run |

The previous report of a campaign failure at 34 idle passes remains unverified. This pass made no changes to the test route or expected totals.

## Address and function index

The following tables use the DOS address and native symbol names from [review.tsv](review.tsv). The evidence column there describes branches and native adaptations for each entry. [routines.tsv](routines.tsv) also lists DOS names and source locations.

### Starting partials

| DOS | Status | Native functions |
| --- | --- | --- |
| 10000 | translated | `win32.c:WinMain`, `win32.c:change_scene`, `game.c:scene_open_view`, `play.c:play_new`, `play.c:initial_game_view`, `dispatch.c:begin_game_event_loop` |
| 10083 | translated | `play.c:play_new`, `mixer.c:mixer_default_captions`, `hud.c:hud_prepare_initial_panel` |
| 10086 | translated | `hud.c:hud_prepare_initial_panel`, `hud.c:hud_panel_animation` |
| 10098 | translated | `init.c:relocate_offset_table`, `init.c:load_script`, `state.c:state_init`, `dialogue.c:dialogue_reset` |
| 102C1 | translated | `intro.c:prologue_slide`, `intro.c:draw_to_back_buffer`, `intro.c:update`, `text.c:text_caption` |
| 10309 | translated | `win32.c:play_startup_credits`, `win32.c:enter_game`, `win32.c:update_at`, `game.c:credits_due` |
| 10580 | translated | `intro.c:intro_begin`, `intro.c:prepare_due`, `intro.c:prepare_intro_row`, `intro.c:present_intro_row`, `intro.c:run_intro_callback`, `intro.c:intro_tick`, `intro.c:stop_intro_row`, `win32.c:enter_game` |
| 10625 | translated | `game.c:scene_step`, `game.c:scene_due`, `win32.c:update_at`, `music.c:music_cursor` |
| 10661 | translated | `game.c:scene_step`, `game.c:scene_due`, `win32.c:update_at`, `intro.c:intro_reached` |
| 10704 | translated | `intro.c:start_callback`, `intro.c:poll_intro_movie`, `intro.c:update` |
| 1071D | translated | `intro.c:play_worm_movie`, `intro.c:schedule_callback`, `intro.c:poll_intro_movie`, `intro.c:intro_tick`, `intro.c:intro_release_effect` |
| 108B6 | translated | `intro.c:slide_in_guard` |
| 10911 | translated | `intro.c:stop_intro_row`, `intro.c:intro_next`, `intro.c:intro_close` |
| 10ACD | translated | `battle.c:start_attack`, `battle.c:attack_callback`, `battle.c:battle_tick`, `battle.c:advance`, `intro.c:intro_attack`, `effects.c:effect_exterior` |
| 10B21 | translated | `battle.c:battle_close`, `play.c:play_reset`, `intro.c:intro_next` |
| 10D8E | translated | `events.c:event_defeat`, `events.c:present_defeat`, `play.c:present_defeat_menu`, `dispatch.c:show_exit_menu`, `dispatch.c:restart_game`, `win32.c:restart_game`, `play.c:defeat_open` |
| 10E77 | translated | `rescue.c:play_desert_rescue_movie`, `rescue.c:rescue_running`, `rescue.c:rescue_stop` |
| 10ED0 | translated | `mirror.c:mirror_draw`, `hud.c:hud_blank_panel`, `play.c:play_mirror` |
| 1121F | translated | `story.c:story_step`, `finale.c:start_story_scene` |
| 114AC | translated | `finale.c:landscape`, `finale.c:credit_picture`, `mirror.c:portrait_pair_begin`, `mirror.c:portrait_pair_step` |
| 11566 | translated | `finale.c:ending_tick`, `finale.c:finale_next` |
| 11860 | translated | `play.c:initial_game_view`, `play.c:enter_game_view`, `play.c:show_game_view`, `hud.c:hud_view_capture`, `hud.c:hud_view_begin` |
| 1189A | translated | `play.c:show_initial_location`, `play.c:enter_clock_location`, `play.c:advance_panel_animation`, `hud.c:hud_view_transition` |
| 11AE7 | translated | `dispatch.c:call_near`, `dispatch.c:idle_portrait_poll`, `portrait.c:portrait_zoom_step` |
| 11B23 | translated | `timegame.c:run_pending_time_update`, `play.c:play_strategy_flags`, `play.c:enter_clock_location`, `play.c:redraw_after_wait`, `timegame.c:advance_phases`, `dispatch.c:poll_game_clock`, `play.c:leave_strategy_map`, `map.c:close_region_overview` |
| 12090 | translated | `messages.c:emperor_begin`, `messages.c:demand_spice` |
| 1241A | translated | `dispatch.c:commit_dialogue_reply`, `dispatch.c:call_near`, `trade.c:trade_answer`, `play.c:play_answer`, `win32.c:present_status`, `play.c:record_dialogue_reply` |
| 12566 | translated | `messages.c:shipment_commit`, `stars.c:shipment_advance`, `stars.c:draw_shot`, `play.c:play_move`, `actors.c:begin_reactions` |
| 1283A | translated | `transmission.c:play_messages`, `transmission.c:list_senders`, `messages.c:find_message`, `dispatch.c:call_near`, `play.c:transmissions_open`, `portrait.c:erase_current_portrait`, `transmission.c:waiting_for_voice` |
| 128A1 | translated | `transmission.c:show_message_sender`, `transmission.c:transmission_tick`, `transmission.c:waiting_for_voice` |
| 128E1 | translated | `messages.c:message_hide_sender`, `messages.c:message_close`, `transmission.c:begin_sender_hide`, `transmission.c:transmission_tick`, `transmission.c:transmission_disconnect` |
| 1290B | translated | `messages.c:message_select`, `messages.c:message_open`, `transmission.c:play_read`, `play.c:play_message_line`, `dispatch.c:call_near`, `actors.c:check_actor_event` |
| 12997 | translated | `dispatch.c:close_transmission`, `transmission.c:transmission_disconnect`, `transmission.c:transmission_tick`, `transmission.c:transmission_reset`, `play.c:finish_transmission` |
| 12B00 | translated | `messages.c:local_report`, `dialogue.c:dialogue_shared`, `play.c:show_line`, `portrait.c:start_portrait_timer` |
| 12C92 | translated | `messages.c:message_background`, `play.c:play_notification`, `play.c:show_line`, `play.c:advance_report_signal`, `transition.c:draw_report_signal` |
| 12DB1 | translated | `finale.c:enter_location`, `finale.c:finish_location_entry`, `play.c:enter_current_location`, `play.c:enter_clock_location`, `play.c:advance_flight`, `play.c:present_entry_view` |
| 12E52 | translated | `finale.c:finish_location_entry`, `travel.c:travel_exhaustion`, `travel.c:travel_rescue`, `rescue.c:event_sun`, `actors.c:begin_reactions`, `play.c:enter_clock_location` |
| 12EB2 | translated | `flight.c:flight_draw`, `flight.c:install_flight_commands`, `play.c:end_launch` |
| 12FFB | translated | `play.c:play_exits`, `hud.c:room_panel`, `hud.c:arrow_at` |
| 13520 | translated | `actors.c:room_event`, `messages.c:message_room_event`, `actors.c:scan_room_events` |
| 13551 | translated | `actors.c:room_event`, `play.c:play_react`, `play.c:advance_flight`, `play.c:play_flight_remark`, `actors.c:scan_room_events` |
| 135AD | translated | `actors.c:actors_move`, `play.c:advance_flight`, `play.c:play_flight_remark`, `actors.c:begin_reactions`, `travel.c:advance` |
| 1368B | translated | `play.c:advance_flight`, `flight.c:flight_cabin`, `portrait.c:portrait_open`, `play.c:show_flight_companion` |
| 136D3 | translated | `actors.c:room_event`, `messages.c:message_room_event`, `play.c:play_move`, `actors.c:scan_room_events` |
| 137B2 | translated | `intro.c:draw_start_location`, `portrait.c:portrait_close`, `location.c:location_draw` |
| 137B5 | translated | `location.c:location_draw`, `travel.c:travel_background`, `play.c:play_room`, `play.c:enter_current_location` |
| 137F4 | translated | `flight.c:flight_resume`, `flight.c:flight_draw`, `play.c:continue_flight` |
| 1388D | translated | `timegame.c:time_sky_handler`, `play.c:play_room`, `play.c:enable_outdoor_sky`, `timegame.c:update_outdoor_sky` |
| 13D83 | translated | `room.c:room_place_actors` |
| 1407E | translated | `flight.c:panel_position`, `travel.c:travel_ride`, `travel.c:get_world_position` |
| 140F9 | translated | `travel.c:scan_sites`, `flight.c:rebuild_flight_commands` |
| 14285 | translated | `play.c:prepare_worm_transport`, `play.c:play_worm`, `travel.c:travel_ride`, `flight.c:prepare_worm` |
| 142D1 | translated | `play.c:play_worm`, `play.c:prepare_worm_transport`, `dispatch.c:call_near`, `portrait.c:erase_current_portrait` |
| 142D9 | translated | `play.c:play_destination`, `play.c:play_worm`, `play.c:play_choose_destination`, `play.c:scroll_map`, `play.c:recenter_active_map`, `dispatch.c:call_near`, `win32.c:cancel_destination`, `play.c:destination_open`, `play.c:take_ornithopter`, `actors.c:actors_relocate` |
| 143E3 | translated | `play.c:play_continue_flight`, `play.c:play_room`, `play.c:close_destination_picker` |
| 1469B | translated | `play.c:play_destination_hover`, `play.c:play_destination_tick`, `play.c:stop_destination_prompt` |
| 14703 | translated | `travel.c:takeoff`, `travel.c:travel_ride`, `travel.c:travel_redirect`, `travel.c:travel_launch_step`, `play.c:play_choose_destination`, `play.c:play_explore`, `play.c:play_depart`, `play.c:start_travel`, `travel.c:start_world_travel`, `play.c:prepare_transport_view` |
| 14795 | translated | `play.c:start_travel`, `play.c:play_launch`, `play.c:end_launch`, `play.c:play_flight_tick`, `travel.c:travel_ride`, `win32.c:wait_departure_voice`, `portrait.c:departure_voice`, `location.c:location_launch`, `flight.c:flight_preload` |
| 147FB | translated | `play.c:animate_ornithopter_poses`, `flight.c:flight_approach`, `flight.c:land_aircraft`, `win32.c:release_takeoff` |
| 14821 | translated | `room.c:aircraft_frame`, `location.c:location_launch`, `flight.c:land_aircraft`, `play.c:animate_ornithopter_poses` |
| 1488A | translated | `flight.c:flight_approach`, `flight.c:land_aircraft`, `travel.c:advance`, `play.c:advance_flight`, `play.c:approach_frame`, `play.c:finish_flight`, `play.c:present_entry_view` |
| 14913 | translated | `events.c:event_worm`, `play.c:enable_outdoor_sky` |
| 1491C | translated | `events.c:play_worm_movie`, `play.c:play_worm_sound`, `win32.c:effect` |
| 14944 | translated | `flight.c:flight_course`, `travel.c:travel_redirect`, `travel.c:takeoff`, `play.c:play_flight_command`, `dispatch.c:call_near`, `travel.c:get_world_position` |
| 149D9 | translated | `flight.c:redraw_inset`, `play.c:play_map`, `play.c:play_pan` |
| 14ABE | translated | `play.c:play_resume`, `play.c:continue_flight`, `flight.c:flight_resume` |
| 14AEB | translated | `flight.c:flight_draw`, `flight.c:flight_worm_frame`, `flight.c:view_frame` |
| 14BB9 | translated | `harvester.c:harvester_tick`, `win32.c:update_at`, `harvester.c:advance_harvester` |
| 14F0C | translated | `play.c:update_flight_view`, `play.c:play_flight_tick`, `play.c:play_skip_flight`, `play.c:advance_flight`, `travel.c:advance`, `flight.c:close_flight_film`, `flight.c:record_flight_position`, `actors.c:begin_reactions` |
| 15944 | translated | `map.c:dispatch_overview_click`, `map.c:map_overview_press`, `map.c:map_overview_move`, `map.c:map_overview_release`, `play.c:play_troop_command` |
| 15A1A | translated | `play.c:enter_dune_map`, `play.c:enter_game_view`, `play.c:play_map`, `hud.c:hud_view_begin`, `hud.c:hud_view_advance` |
| 15A56 | translated | `map.c:init_dune_map_frame`, `play.c:play_map`, `map.c:map_strategy_at`, `map.c:map_tick` |
| 15A9A | translated | `map.c:map_strategy_at`, `play.c:play_map_screen`, `play.c:redraw_dune_map` |
| 15B10 | translated | `play.c:recenter_active_map`, `play.c:play_map`, `play.c:reset_and_redraw_panned_map` |
| 15BA0 | translated | `panel.c:reset_secondary_clip_rect`, `map.c:map_leave_strategy_map`, `battle.c:start_attack` |
| 15BA8 | translated | `panel.c:reset_sprite_clip`, `map.c:map_leave_strategy_map`, `stars.c:centered`, `globe.c:panels` |
| 15D50 | translated | `map.c:invalidate_map_location`, `flight.c:flight_map_visible`, `combat.c:combat_check_attack`, `troops.c:mark_ecology` |
| 15D6D | translated | `map.c:map_strategy`, `play.c:redraw_changed_map`, `flight.c:flight_redraw_map` |
| 1600E | translated | `map.c:draw_map_site_details` |
| 16A33 | translated | `troops.c:special_task`, `ecology.c:equipment_search` |
| 16A35 | translated | `troops.c:special_task`, `troops.c:troop_order`, `play.c:play_troop_command` |
| 16C6F | translated | `economy.c:economy_update`, `economy.c:merge_troop`, `map.c:remove_troop_marker` |
| 17317 | translated | `combat.c:combat_begin_battle`, `combat.c:combat_flash`, `combat.c:combat_end_battle`, `combat.c:combat_battle`, `battle.c:battle_tick`, `timegame.c:finish_battle_update`, `win32.c:finish_attack` |
| 17B58 | translated | `troops.c:troop_end_contact`, `map.c:map_end_contact`, `play.c:begin_report`, `play.c:play_reset` |
| 17BA3 | translated | `play.c:chief_panel`, `map.c:map_chief_report` |
| 17BB9 | translated | `troops.c:chief_event`, `troops.c:troop_order`, `ecology.c:equipment_search`, `play.c:play_react` |
| 17BE0 | translated | `play.c:play_equipment`, `play.c:refresh_chief_report` |
| 17C02 | translated | `play.c:chief_panel`, `dialogue.c:dialogue_report`, `map.c:map_chief_report`, `play.c:unpack_assigned_gear`, `map.c:draw_report_gear` |
| 180DF | translated | `map.c:show_march_prompt`, `map.c:present_march_phrase`, `map.c:map_scene_march_prompt`, `portrait.c:portrait_march_voice`, `play.c:play_dispatch` |
| 18256 | translated | `play.c:play_dispatch`, `play.c:play_dispatch_pick`, `troops.c:troop_route_add` |
| 18770 | translated | `play.c:restore_strategy_menu_after_report` |
| 18850 | translated | `play.c:play_map_scroll`, `play.c:play_map`, `play.c:recenter_active_map`, `play.c:reset_and_redraw_panned_map` |
| 18865 | translated | `map.c:summary_line`, `text.c:text_read`, `play.c:mark_phrase` |
| 188AF | translated | `text.c:begin_phrase`, `text.c:text_spoken_page`, `play.c:show_line`, `play.c:mark_phrase`, `map.c:map_scene_phrase`, `events.c:present_defeat`, `finale.c:speech` |
| 18B11 | translated | `text.c:paragraph`, `text.c:prepare_phrase_background`, `text.c:text_balloon`, `text.c:book_text` |
| 18C8A | translated | `portrait.c:erase_previous_phrase`, `portrait.c:erase_caption`, `portrait.c:draw_portrait_frame` |
| 18CCD | translated | `text.c:prepare_phrase_background`, `text.c:text_balloon`, `text.c:text_obituary`, `text.c:book_text`, `text.c:text_caption`, `text.c:text_subtitles`, `text.c:chief_text` |
| 1908C | translated | `portrait.c:restore_caption_strip`, `portrait.c:refresh`, `text.c:text_subtitles` |
| 19123 | translated | `portrait.c:resolve_actor_appearance`, `room.c:draw_actor` |
| 191A0 | translated | `portrait.c:load_portrait_animation`, `mirror.c:load_reflection`, `portrait.c:portrait_obituary` |
| 1920F | translated | `portrait.c:select_portrait_sheet`, `portrait.c:load_portrait_animation` |
| 19215 | translated | `dispatch.c:dispatch_room_or_companion_click`, `dispatch.c:call_actor_handler`, `dispatch.c:open_chief_conversation` |
| 19584 | translated | `combat.c:combat_overpower`, `dialogue.c:dialogue_shared`, `play.c:play_troop_command` |
| 196B5 | translated | `dialogue.c:evaluate_reminders`, `dialogue.c:select_line`, `dialogue.c:finish_dialogue_line` |
| 196D8 | translated | `dialogue.c:dialogue_shared`, `dialogue.c:dialogue_shared_record`, `play.c:show_line`, `play.c:advance_flight` |
| 196F1 | translated | `actors.c:room_event`, `dialogue.c:dialogue_event`, `actors.c:check_actor_event` |
| 19719 | translated | `dialogue.c:next_telepathic_report`, `dialogue.c:dialogue_report` |
| 1978E | translated | `play.c:portrait`, `play.c:show_flight_companion`, `flight.c:suspend_flight_view`, `portrait.c:open_face`, `portrait.c:portrait_caption` |
| 197CF | translated | `dispatch.c:close_conversation`, `actors.c:actor_end_dialogue`, `play.c:play_resume`, `portrait.c:erase_previous_phrase` |
| 19945 | translated | `portrait.c:start_portrait_timer`, `portrait.c:portrait_timer`, `portrait.c:portrait_step`, `portrait.c:stop_portrait_animation` |
| 1998E | translated | `mirror.c:exchange_reflections`, `mirror.c:advance_portraits` |
| 199B2 | translated | `mirror.c:exchange_words` |
| 19BB1 | translated | `portrait.c:draw_portrait_frame`, `portrait.c:refresh`, `portrait.c:restore_caption_strip` |
| 19D94 | translated | `portrait.c:draw_translated_portrait_part`, `portrait.c:draw_mouth`, `portrait.c:portrait_crop` |
| 19EF1 | translated | `portrait.c:replay_dialogue_voice`, `portrait.c:portrait_repeat`, `portrait.c:start_dialogue_voice` |
| 19F40 | translated | `dialogue.c:prepare_dialogue_display`, `dialogue.c:select_speaker`, `play.c:show_line` |
| 19F9E | translated | `dialogue.c:select_line`, `dialogue.c:scan_dialogue`, `dialogue.c:select_phrase`, `text.c:begin_phrase_buffer`, `text.c:finish_phrase_buffer`, `dialogue.c:dialogue_spoken_page`, `play.c:present_line` |
| 1A03F | translated | `dialogue.c:finish_dialogue_line`, `dialogue.c:dialogue_finish_page`, `dialogue.c:restore_caption_mode`, `play.c:present_line`, `play.c:continue_dialogue_line`, `play.c:hold_story_scene` |
| 1A637 | translated | `mixer.c:set_speech_volume`, `mixer.c:mixer_pcm` |
| 1A650 | translated | `mixer.c:set_music_volume`, `mixer.c:music_target`, `fm.c:fm_start`, `music.c:load_track` |
| 1A7A5 | translated | `portrait.c:stop_dialogue_voice`, `win32.c:stop_voice` |
| 1A83F | translated | `portrait.c:prepare_actor_voice`, `portrait.c:load_voice`, `archive.c:archive_voice` |
| 1A87E | translated | `portrait.c:calibration_step`, `portrait.c:portrait_calibrate_speech_ticks`, `win32.c:init_sound_drivers` |
| 1A8BC | translated | `portrait.c:format_voice_filename`, `portrait.c:voice_hex_digit`, `portrait.c:load_voice`, `dialogue.c:dialogue_spoken` |
| 1A90B | translated | `archive.c:archive_voice`, `archive.c:seek_and_read_stream` |
| 1A93F | translated | `archive.c:seek_and_read_stream` |
| 1A9A1 | translated | `archive.c:close_stream` |
| 1A9B9 | translated | `audio_win.c:refill_voice_buffer`, `audio_win.c:audio_speech_done` |
| 1A9E7 | translated | `portrait.c:voice_stream_done`, `portrait.c:portrait_set_speech_done`, `audio_win.c:audio_speech_done` |
| 1A9F4 | translated | `hnm.c:movie_voice`, `hnm.c:copy_movie_sound` |
| 1AA0F | translated | `hnm.c:start_movie_sound`, `hnm.c:movie_voice` |
| 1AA70 | translated | `hnm.c:copy_movie_sound` |
| 1AB15 | translated | `audio_win.c:audio_effect`, `effects.c:effect_resident` |
| 1AB45 | translated | `play.c:play_special_voice`, `win32.c:wait_voice`, `win32.c:poll_special_voice` |
| 1AB4F | translated | `portrait.c:narrator_voice`, `archive.c:archive_voice`, `win32.c:play_narrator_pcm`, `win32.c:poll_special_voice`, `win32.c:stop_voice` |
| 1AB92 | translated | `win32.c:poll_special_voice`, `audio_win.c:audio_speech_done`, `win32.c:stop_voice` |
| 1ABA3 | translated | `audio_win.c:audio_speech_done` |
| 1ABA9 | translated | `play.c:wait_special_voice`, `win32.c:wait_voice_active`, `win32.c:poll_special_voice`, `portrait.c:clear_voice_active` |
| 1ABD5 | translated | `play.c:wait_for_voice`, `actors.c:actors_move`, `story.c:story_water` |
| 1ABDB | translated | `effects.c:effect_preload`, `intro.c:intro_sietch_room4` |
| 1ABE9 | translated | `effects.c:effect_load`, `effects.c:effect_resident` |
| 1AC14 | translated | `audio_win.c:release_buffers`, `audio_win.c:audio_stop_speech`, `win32.c:stop_voice` |
| 1AC30 | translated | `audio_win.c:audio_release_effect`, `win32.c:release_takeoff`, `win32.c:release_sound_loop` |
| 1ACE6 | translated | `music.c:poll_music`, `music.c:music_cd_ready`, `music.c:music_tick` |
| 1AD43 | translated | `music.c:play_pending_music` |
| 1AD5E | translated | `music.c:music_scene`, `music.c:music_context`, `music.c:music_fade_out`, `finale.c:select_scene_music`, `win32.c:soundtrack` |
| 1ADE0 | translated | `mixer.c:lower_music_for_speech`, `mixer.c:music_target`, `fm.c:fm_tick`, `music.c:music_tick` |
| 1ADED | translated | `mixer.c:restore_music_volume`, `mixer.c:music_target`, `fm.c:fm_tick`, `music.c:music_tick` |
| 1AE04 | translated | `music.c:poll_pending_music`, `music.c:play_pending_music` |
| 1AE28 | translated | `mixer.c:mixer_has_music`, `win32.c:init_sound_drivers` |
| 1AE2F | translated | `mixer.c:mixer_has_voice`, `audio_win.c:audio_probe`, `win32.c:init_sound_drivers` |
| 1AE3F | translated | `music.c:allocate_music_buffer` |
| 1AE54 | translated | `audio_win.c:allocate_voice_buffer`, `audio_win.c:refill_voice_buffer` |
| 1AE62 | translated | `music.c:load_music_resource`, `music.c:load_track` |
| 1AEB7 | translated | `music.c:music_stop`, `music.c:silence` |
| 1AEC6 | translated | `music.c:check_music_enabled`, `mixer.c:mixer_has_music` |
| 1B1EE | translated | `visions.c:play_book_clip`, `visions.c:update_hnm_with_input`, `win32.c:wait_film_audio`, `portrait.c:begin_film_voice`, `portrait.c:clear_voice_active` |
| 1B3B0 | translated | `dispatch.c:load_save_slot`, `dispatch.c:finish_globe_slide`, `slots.c:slot_load`, `state.c:restore_image`, `events.c:event_restore_slot`, `win32.c:restart_game` |
| 1B827 | translated | `globe.c:globe_page`, `hud.c:hud_globe`, `play.c:play_globe` |
| 1B8F3 | translated | `globe.c:globe_toggle`, `globe.c:slide_step`, `globe.c:panels` |
| 1B915 | translated | `globe.c:globe_toggle`, `globe.c:slide_step`, `globe.c:panels` |
| 1BAF1 | translated | `globe.c:rotate_globe_to_player`, `globe.c:marker` |
| 1BC64 | translated | `globe.c:globe_point`, `globe.c:publish_globe`, `play.c:play_globe_map`, `play.c:open_map_from_globe`, `play.c:zoom_globe_into_map` |
| 1C085 | translated | `panel.c:select_scratch_buffer`, `flight.c:redraw_inset`, `flight.c:navigation`, `text.c:compact_caption` |
| 1C08E | translated | `win32.c:select_front_buffer`, `game.c:copy_full_page_to_front`, `win32.c:paint` |
| 1C097 | translated | `intro.c:draw_to_back_buffer`, `intro.c:draw`, `intro.c:prologue_slide` |
| 1C0D5 | translated | `globe_zoom.c:pixelate`, `transition.c:draw_report_signal`, `ripple.c:advance`, `transition.c:backdrop_effect`, `hud.c:hud_view_effect`, `menu_motion.c:effect` |
| 1C0E8 | translated | `map.c:map_report_frame`, `map.c:map_popup_frame`, `map.c:map_inset_zoom_frame`, `play.c:play_equipment_frame` |
| 1C0F4 | translated | `win32.c:publish_palette`, `win32.c:paint` |
| 1C102 | translated | `intro.c:draw_to_back_buffer`, `intro.c:intro_transition`, `intro.c:intro_transition_tick`, `transition.c:transition_draw`, `game.c:copy_full_page_to_front` |
| 1C108 | translated | `transition.c:draw_map_transition`, `transition.c:reveal_globe`, `transition.c:reveal_map`, `transition.c:transition_draw`, `transition.c:book_fold`, `hud.c:hud_view_transition` |
| 1C13E | translated | `sprite.c:sprite_select_sheet`, `sprite.c:sprite_release_sheet`, `intro.c:select_sprite_sheet`, `battle.c:start_attack`, `map.c:invalidate_marker_area` |
| 1C202 | translated | `battle.c:spawn`, `map.c:centered` |
| 1C22F | translated | `sprite.c:sprite_draw_ex`, `sprite.c:draw` |
| 1C343 | translated | `stars.c:centered` |
| 1C370 | translated | `sprite.c:sprite_tile`, `text.c:text_balloon`, `battle.c:start_attack` |
| 1C412 | translated | `portrait.c:portrait_save_backdrop`, `intro.c:draw_start_location`, `intro.c:slide_in_guard` |
| 1C43E | translated | `panel.c:restore_view_from_backdrop`, `battle.c:start_attack`, `flight.c:draw_panel`, `globe.c:slide_step` |
| 1C474 | translated | `panel.c:save_view_to_backdrop`, `globe.c:globe_toggle`, `flight.c:view_frame` |
| 1C477 | translated | `portrait.c:save_backdrop_rectangle`, `portrait.c:open_face` |
| 1C49A | translated | `game.c:copy_full_page_to_back`, `intro.c:intro_capture`, `intro.c:intro_transition` |
| 1C4AA | translated | `panel.c:copy_front_rectangle`, `hud.c:hud_refresh_clock`, `hud.c:hud_panel_pose` |
| 1C4CD | translated | `game.c:copy_full_page_to_front`, `game.c:scene_step`, `intro.c:intro_transition_tick` |
| 1C4ED | translated | `panel.c:present_clip_rectangle`, `panel.c:present_screen_rectangle`, `globe.c:publish_globe`, `flight.c:draw_panel` |
| 1C53E | translated | `panel.c:draw_panel_line`, `panel.c:draw_masked_line`, `map.c:route_line` |
| 1C560 | translated | `panel.c:outline_panel_rectangle`, `globe_zoom.c:outline`, `map.c:draw_map_border`, `map.c:draw_overview_body` |
| 1C58A | translated | `battle.c:advance`, `map.c:remove_moving_sprite`, `map.c:invalidate_marker_area` |
| 1C60B | translated | `battle.c:spawn`, `map.c:spawn_moving_sprite` |
| 1C661 | translated | `map.c:step_moving_sprite`, `battle.c:advance`, `battle.c:invalidate_projectile` |
| 1C6AD | translated | `map.c:invalidate_sprite_rectangle`, `map.c:redraw_troops`, `battle.c:paint` |
| 1C868 | translated | `portrait.c:play_portrait_zoom`, `portrait.c:portrait_zoom_step`, `dispatch.c:idle_portrait_poll`, `zoom.c:zoom_draw` |
| 1C8FB | translated | `events.c:play_hnm_with_panel_callback`, `portrait.c:portrait_save_backdrop`, `panel.c:present_view_rect` |
| 1C93C | translated | `hnm.c:read_hnm_header`, `hnm.c:hnm_loop_directory`, `hnm.c:movie_open_id`, `archive.c:archive_movie` |
| 1C9F4 | translated | `hnm.c:movie_next`, `game.c:scene_due`, `game.c:scene_step` |
| 1CA1B | translated | `hnm.c:movie_open_id`, `hnm.c:load_first_hnm_block`, `hnm.c:movie_next`, `hnm.c:start_movie_sound` |
| 1CA60 | translated | `hnm.c:movie_prepare`, `hnm.c:refill_hnm`, `hnm.c:decode_hnm_frame`, `hnm.c:movie_next`, `game.c:scene_due` |
| 1CB1A | translated | `hnm.c:read_hnm_blocks`, `hnm.c:hnm_space`, `hnm.c:write_hnm_reference`, `hnm.c:consume_hnm_block`, `flight.c:select_clip` |
| 1CC0C | translated | `hnm.c:begin_hnm_block` |
| 1CC4E | translated | `hnm.c:consume_hnm_block` |
| 1CC85 | translated | `hnm.c:movie_finished`, `hnm.c:read_hnm_blocks`, `game.c:scene_due`, `visions.c:visions_tick` |
| 1CDA0 | translated | `hnm.c:load_first_hnm_block`, `hnm.c:consume_hnm_block` |
| 1CDBF | translated | `archive.c:archive_movie`, `hnm.c:read_hnm_bytes` |
| 1CE07 | translated | `hnm.c:reset_hnm_read_ahead`, `hnm.c:read_hnm_header`, `hnm.c:consume_hnm_block` |
| 1CE1A | translated | `hnm.c:reset_hnm_input`, `hnm.c:movie_open`, `hnm.c:movie_close` |
| 1CE6C | translated | `state.c:movie_flags`, `flight.c:init_hnm_descriptors`, `flight.c:open_and_cache_hnm_range` |
| 1CF1B | translated | `game.c:scene_step`, `game.c:draw_caption`, `win32.c:enter_game`, `win32.c:update_at` |
| 1D1A6 | translated | `text.c:draw_positioned_labels`, `globe.c:results_labels` |
| 1D717 | translated | `hud.c:room_panel`, `hud.c:hud_destination` |
| 1D815 | translated | `dispatch.c:begin_game_event_loop`, `dispatch.c:game_event_loop`, `dispatch.c:dispatch_event_input`, `dispatch.c:sample_event_input`, `win32.c:run_event_loop` |
| 1DD63 | translated | `play.c:check_skip_input`, `win32.c:wait_tick`, `win32.c:wait_skip_input`, `input_win.c:input_stick_press` |
| 1DDB0 | translated | `play.c:wait_for_ticks_or_input`, `play.c:check_skip_input`, `story.c:story_water`, `finale.c:finale_tick` |
| 1DDF0 | translated | `intro.c:schedule_callback`, `intro.c:intro_speech_status`, `intro.c:intro_tick`, `win32.c:update_at` |
| 1DE0C | translated | `music.c:music_cursor`, `adlib.c:adlib_position`, `intro.c:intro_reached`, `intro.c:intro_tick`, `win32.c:update_at` |
| 1DF1E | translated | `dispatch.c:poll_pointer_input`, `dispatch.c:aim_pointer`, `input_win.c:input_fire`, `input_win.c:input_poll`, `input_win.c:input_ignore_mouse`, `input_win.c:input_keyboard` |
| 1E353 | translated | `play.c:call_with_minimum_delay`, `win32.c:wait_tick`, `play.c:check_skip_input` |
| 1E4AD | translated | `init.c:parse_command_line`, `win32.c:WinMain`, `slots.c:slots_open_directory` |
| 1E56B | translated | `init.c:next_option_char` |
| 1E594 | translated | `state.c:state_init`, `win32.c:WinMain`, `win32.c:init_sound_drivers`, `input_win.c:input_ignore_mouse`, `input_win.c:input_position` |
| 1E76A | translated | `win32.c:init_sound_drivers`, `audio_win.c:audio_probe`, `portrait.c:portrait_calibrate_speech_ticks`, `mixer.c:mixer_devices` |
| 1EFBA | translated | `music.c:music_tick`, `win32.c:update_at` |

### Additional ledger edits

| DOS | Status | Native functions |
| --- | --- | --- |
| 14937 | translated | `events.c:check_worm_movie_status`, `play.c:play_worm_sound`, `intro.c:update`, `audio_win.c:audio_release_effect` |
| 1542F | translated | `map.c:redraw_region_overview`, `map.c:redraw_strategy_overview`, `map.c:draw_overview_body`, `map.c:draw_overview_legend` |
| 1B98B | matched | `globe.c:publish_globe` |
| 1BAF2 | matched | `globe.c:marker`, `globe.c:publish_globe` |
| 1BC0C | matched | `globe.c:marker`, `globe.c:publish_globe` |
| 1CE4B | translated | `hnm.c:movie_schedule_transition`, `hnm.c:read_hnm_blocks`, `flight.c:flight_approach` |
| 1CE53 | platform | flight.c:flight_preload, state.c:movie_flags |
| 1CEB0 | platform | flight.c:open_and_cache_hnm_range, flight.c:landscape, archive.c:archive_prefix |
| 1D64E | translated | `hud.c:clear_command_hover`, `play.c:wait_for_ticks_or_input` |

## Changed files in src

`actors.c`, `actors.h`, `adlib.c`, `adlib.h`, `archive.c`, `archive.h`, `audio_win.c`, `audio_win.h`, `battle.c`, `combat.c`, `combat.h`, `danger.c`, `danger.h`, `dialogue.c`, `dialogue.h`, `dispatch.c`, `dispatch.h`, `ecology.c`, `economy.c`, `effects.c`, `effects.h`, `events.c`, `finale.c`, `flight.c`, `flight.h`, `fm.c`, `game.c`, `game.h`, `globe.c`, `globe.h`, `globe_zoom.c`, `harvester.c`, `hnm.c`, `hnm.h`, `hud.c`, `hud.h`, `init.c`, `init.h`, `input_win.c`, `input_win.h`, `intro.c`, `intro.h`, `location.c`, `map.c`, `map.h`, `messages.c`, `messages.h`, `mirror.c`, `mixer.c`, `mixer.h`, `music.c`, `music.h`, `panel.c`, `panel.h`, `play.c`, `play.h`, `portrait.c`, `portrait.h`, `rescue.c`, `room.c`, `slots.c`, `slots.h`, `sprite.c`, `sprite.h`, `stars.c`, `state.c`, `state.h`, `story.c`, `text.c`, `text.h`, `timegame.c`, `timegame.h`, `transition.c`, `transition.h`, `transmission.c`, `travel.c`, `travel.h`, `troops.c`, `troops.h`, `visions.c`, `win32.c`, `world.h`.
