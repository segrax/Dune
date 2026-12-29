cmake_minimum_required(VERSION 3.20)
project(Dune LANGUAGES C)
# Link the C runtime statically, so dune.exe runs without the Visual C++
# redistributable.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/W4 /utf-8)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

add_library(opl3 STATIC third_party/nuked-opl3/opl3.c)
target_include_directories(opl3 PUBLIC third_party/nuked-opl3)
if(MSVC)
  target_compile_options(opl3 PRIVATE /W2)
endif()
add_library(dune_core STATIC
  src/adlib.c src/fm.c src/cursor.c src/joystick.c src/pointer.c
  src/archive.c src/init.c src/game.c src/hnm.c src/transition.c
  src/sprite.c src/room.c src/ripple.c src/hud.c src/panel.c src/portrait.c src/zoom.c src/text.c src/phrase.c
  src/state.c src/dialogue.c src/map.c src/play.c src/dispatch.c
  src/actors.c src/location.c src/timegame.c src/travel.c src/harvester.c src/economy.c src/flight.c
  src/troops.c src/messages.c src/console.c src/transmission.c src/menu_motion.c src/mirror.c src/globe.c src/globe_zoom.c src/combat.c src/events.c src/rescue.c src/music.c src/story.c
  src/ecology.c src/finale.c src/trade.c src/visions.c src/danger.c src/mixer.c src/speech.c src/effects.c src/slots.c src/save_files.c src/settings.c src/enhance.c src/map_wide.c src/intro.c src/stars.c src/battle.c
  src/tables.c src/startup.c src/dos_image.c src/code_tables.c)
target_include_directories(dune_core PUBLIC src)
target_link_libraries(dune_core PUBLIC opl3)

add_executable(audit_dialogue EXCLUDE_FROM_ALL tools/audit_dialogue.c)
target_link_libraries(audit_dialogue PRIVATE dune_core)
add_executable(arrival_probe EXCLUDE_FROM_ALL tools/arrival_probe.c)
target_link_libraries(arrival_probe PRIVATE dune_core)
add_executable(panel_probe EXCLUDE_FROM_ALL tools/panel_probe.c)
target_link_libraries(panel_probe PRIVATE dune_core)
add_executable(clock_probe EXCLUDE_FROM_ALL tools/clock_probe.c)
target_link_libraries(clock_probe PRIVATE dune_core)
add_executable(pause_probe EXCLUDE_FROM_ALL tools/pause_probe.c)
target_link_libraries(pause_probe PRIVATE dune_core)
add_executable(text_probe EXCLUDE_FROM_ALL tools/text_probe.c)
target_link_libraries(text_probe PRIVATE dune_core)
add_executable(hud_probe EXCLUDE_FROM_ALL tools/hud_probe.c)
target_link_libraries(hud_probe PRIVATE dune_core)
add_executable(hover_probe EXCLUDE_FROM_ALL tools/hover_probe.c)
target_link_libraries(hover_probe PRIVATE dune_core)
add_executable(portrait_probe EXCLUDE_FROM_ALL tools/portrait_probe.c)
target_link_libraries(portrait_probe PRIVATE dune_core)
add_executable(start_probe EXCLUDE_FROM_ALL tools/start_probe.c)
target_link_libraries(start_probe PRIVATE dune_core)
add_executable(harvester_probe EXCLUDE_FROM_ALL tools/harvester_probe.c)
target_link_libraries(harvester_probe PRIVATE dune_core)
add_executable(ui_probe EXCLUDE_FROM_ALL tools/ui_probe.c)
target_link_libraries(ui_probe PRIVATE dune_core)
add_executable(ripple_probe EXCLUDE_FROM_ALL tools/ripple_probe.c)
target_link_libraries(ripple_probe PRIVATE dune_core)
add_executable(room_probe EXCLUDE_FROM_ALL tools/room_probe.c)
target_link_libraries(room_probe PRIVATE dune_core)
add_executable(dos_probe EXCLUDE_FROM_ALL tools/dos_probe.c)
target_link_libraries(dos_probe PRIVATE dune_core)
add_executable(archive_probe EXCLUDE_FROM_ALL tools/archive_probe.c)
target_link_libraries(archive_probe PRIVATE dune_core)
add_executable(sim_probe EXCLUDE_FROM_ALL tools/sim_probe.c)
target_link_libraries(sim_probe PRIVATE dune_core)
add_executable(flow_probe EXCLUDE_FROM_ALL tools/flow_probe.c)
target_link_libraries(flow_probe PRIVATE dune_core)
add_executable(course_probe EXCLUDE_FROM_ALL tools/course_probe.c)
target_link_libraries(course_probe PRIVATE dune_core)
add_executable(play_probe EXCLUDE_FROM_ALL tools/play_probe.c)
target_link_libraries(play_probe PRIVATE dune_core)
add_executable(talk_probe EXCLUDE_FROM_ALL tools/talk_probe.c)
target_link_libraries(talk_probe PRIVATE dune_core)
add_executable(stream_probe EXCLUDE_FROM_ALL tools/stream_probe.c)
target_link_libraries(stream_probe PRIVATE dune_core)
add_executable(flight_stream_probe EXCLUDE_FROM_ALL tools/flight_stream_probe.c)
target_link_libraries(flight_stream_probe PRIVATE dune_core)
add_executable(film_probe EXCLUDE_FROM_ALL tools/film_probe.c)
target_link_libraries(film_probe PRIVATE dune_core)
add_executable(event_film_probe EXCLUDE_FROM_ALL tools/event_film_probe.c)
target_link_libraries(event_film_probe PRIVATE dune_core)
add_executable(flight_course_probe EXCLUDE_FROM_ALL tools/flight_course_probe.c)
target_link_libraries(flight_course_probe PRIVATE dune_core)
add_executable(resource_probe EXCLUDE_FROM_ALL tools/resource_probe.c)
target_link_libraries(resource_probe PRIVATE dune_core)
add_executable(visions_probe EXCLUDE_FROM_ALL tools/visions_probe.c)
target_link_libraries(visions_probe PRIVATE dune_core)
add_executable(intro_probe EXCLUDE_FROM_ALL tools/intro_probe.c)
target_link_libraries(intro_probe PRIVATE dune_core)
add_executable(roomdraw_probe EXCLUDE_FROM_ALL tools/roomdraw_probe.c)
target_link_libraries(roomdraw_probe PRIVATE dune_core)
add_executable(viewchange_probe EXCLUDE_FROM_ALL tools/viewchange_probe.c)
target_link_libraries(viewchange_probe PRIVATE dune_core)
add_executable(viewfx_probe EXCLUDE_FROM_ALL tools/viewfx_probe.c)
target_link_libraries(viewfx_probe PRIVATE dune_core)
add_executable(waits_probe EXCLUDE_FROM_ALL tools/waits_probe.c)
target_link_libraries(waits_probe PRIVATE dune_core)
add_executable(saves_probe EXCLUDE_FROM_ALL tools/saves_probe.c)
target_link_libraries(saves_probe PRIVATE dune_core)
add_executable(mapflow_probe EXCLUDE_FROM_ALL tools/mapflow_probe.c)
target_link_libraries(mapflow_probe PRIVATE dune_core)
add_executable(r3map_probe EXCLUDE_FROM_ALL tools/r3map_probe.c)
target_link_libraries(r3map_probe PRIVATE dune_core)
add_executable(toggle_probe EXCLUDE_FROM_ALL tools/toggle_probe.c)
target_link_libraries(toggle_probe PRIVATE dune_core)
add_executable(eventloop_probe EXCLUDE_FROM_ALL tools/eventloop_probe.c)
target_link_libraries(eventloop_probe PRIVATE dune_core)
add_executable(commroom_probe EXCLUDE_FROM_ALL tools/commroom_probe.c)
target_link_libraries(commroom_probe PRIVATE dune_core)
add_executable(scenemenu_probe EXCLUDE_FROM_ALL tools/scenemenu_probe.c)
target_link_libraries(scenemenu_probe PRIVATE dune_core)
add_executable(poll_probe EXCLUDE_FROM_ALL tools/poll_probe.c)
target_link_libraries(poll_probe PRIVATE dune_core)
add_executable(shipment_probe EXCLUDE_FROM_ALL tools/shipment_probe.c)
target_link_libraries(shipment_probe PRIVATE dune_core)
add_executable(signal_probe EXCLUDE_FROM_ALL tools/signal_probe.c)
target_link_libraries(signal_probe PRIVATE dune_core)
add_executable(chiefreport_probe EXCLUDE_FROM_ALL tools/chiefreport_probe.c)
target_link_libraries(chiefreport_probe PRIVATE dune_core)
add_executable(mappopup_probe EXCLUDE_FROM_ALL tools/mappopup_probe.c)
target_link_libraries(mappopup_probe PRIVATE dune_core)
add_executable(picker_probe EXCLUDE_FROM_ALL tools/picker_probe.c)
target_link_libraries(picker_probe PRIVATE dune_core)
add_executable(cabin_probe EXCLUDE_FROM_ALL tools/cabin_probe.c)
target_link_libraries(cabin_probe PRIVATE dune_core)
add_executable(report_probe EXCLUDE_FROM_ALL tools/report_probe.c)
target_link_libraries(report_probe PRIVATE dune_core)
add_executable(flightdraw_probe EXCLUDE_FROM_ALL tools/flightdraw_probe.c)
target_link_libraries(flightdraw_probe PRIVATE dune_core)
add_executable(page_probe EXCLUDE_FROM_ALL tools/page_probe.c tools/page_map.c)
target_link_libraries(page_probe PRIVATE dune_core)
add_executable(simcall_probe EXCLUDE_FROM_ALL tools/simcall_probe.c tools/simcall_troops.c tools/simcall_combat.c tools/simcall_time.c tools/simcall_economy.c tools/simcall_ecology.c tools/simcall_state.c)
target_link_libraries(simcall_probe PRIVATE dune_core)
add_executable(cutscene_probe EXCLUDE_FROM_ALL tools/cutscene_probe.c)
target_link_libraries(cutscene_probe PRIVATE dune_core)
add_executable(credit_probe EXCLUDE_FROM_ALL tools/credit_probe.c)
target_link_libraries(credit_probe PRIVATE dune_core)
target_sources(simcall_probe PRIVATE tools/simcall_battle.c)
add_executable(devcall_probe EXCLUDE_FROM_ALL tools/devcall_probe.c)
target_link_libraries(devcall_probe PRIVATE dune_core)
add_executable(musiccall_probe EXCLUDE_FROM_ALL tools/musiccall_probe.c)
target_link_libraries(musiccall_probe PRIVATE dune_core)
add_executable(startcall_probe EXCLUDE_FROM_ALL tools/startcall_probe.c)
target_link_libraries(startcall_probe PRIVATE dune_core)
add_executable(initcall_probe EXCLUDE_FROM_ALL tools/initcall_probe.c tools/initcall_state.c)
target_link_libraries(initcall_probe PRIVATE dune_core)
add_executable(soundcall_probe EXCLUDE_FROM_ALL tools/soundcall_probe.c)
target_link_libraries(soundcall_probe PRIVATE dune_core)
add_executable(voicecall_probe EXCLUDE_FROM_ALL tools/voicecall_probe.c)
target_link_libraries(voicecall_probe PRIVATE dune_core)
add_executable(backdrop_probe EXCLUDE_FROM_ALL tools/backdrop_probe.c)
target_link_libraries(backdrop_probe PRIVATE dune_core)
add_executable(bookclip_probe EXCLUDE_FROM_ALL tools/bookclip_probe.c)
target_link_libraries(bookclip_probe PRIVATE dune_core)
add_executable(drawtrans_probe EXCLUDE_FROM_ALL tools/drawtrans_probe.c)
target_link_libraries(drawtrans_probe PRIVATE dune_core)
add_executable(reportfx_probe EXCLUDE_FROM_ALL tools/reportfx_probe.c)
target_link_libraries(reportfx_probe PRIVATE dune_core)
add_executable(backdropfx_probe EXCLUDE_FROM_ALL tools/backdropfx_probe.c)
target_link_libraries(backdropfx_probe PRIVATE dune_core)
add_executable(creditstimer_probe EXCLUDE_FROM_ALL tools/creditstimer_probe.c)
target_link_libraries(creditstimer_probe PRIVATE dune_core)
add_executable(dialoguecall_probe EXCLUDE_FROM_ALL tools/dialoguecall_probe.c)
target_link_libraries(dialoguecall_probe PRIVATE dune_core)
add_executable(dialogue_probe EXCLUDE_FROM_ALL tools/dialogue_probe.c)
target_link_libraries(dialogue_probe PRIVATE dune_core)
add_executable(phrase_probe EXCLUDE_FROM_ALL tools/phrase_probe.c)
target_link_libraries(phrase_probe PRIVATE dune_core)
add_executable(phrase188_probe EXCLUDE_FROM_ALL tools/phrase188_probe.c)
target_link_libraries(phrase188_probe PRIVATE dune_core)
add_executable(defeatcall_probe EXCLUDE_FROM_ALL tools/defeatcall_probe.c)
target_link_libraries(defeatcall_probe PRIVATE dune_core)
add_executable(uicall_probe EXCLUDE_FROM_ALL tools/uicall_probe.c tools/uicall_map.c tools/uicall_battle.c tools/uicall_combat.c tools/uicall_danger.c tools/uicall_ecology.c)
target_link_libraries(uicall_probe PRIVATE dune_core)
add_executable(prologue_probe EXCLUDE_FROM_ALL tools/prologue_probe.c)
target_link_libraries(prologue_probe PRIVATE dune_core)
add_executable(ending_probe EXCLUDE_FROM_ALL tools/ending_probe.c)
target_link_libraries(ending_probe PRIVATE dune_core)
add_executable(launch_probe EXCLUDE_FROM_ALL tools/launch_probe.c)
target_link_libraries(launch_probe PRIVATE dune_core)
add_executable(talkflow_probe EXCLUDE_FROM_ALL tools/talkflow_probe.c)
target_link_libraries(talkflow_probe PRIVATE dune_core)
add_executable(reaction_probe EXCLUDE_FROM_ALL tools/reaction_probe.c)
target_link_libraries(reaction_probe PRIVATE dune_core)
add_executable(present_probe EXCLUDE_FROM_ALL tools/present_probe.c)
target_link_libraries(present_probe PRIVATE dune_core)
add_executable(montage_probe EXCLUDE_FROM_ALL tools/montage_probe.c)
target_link_libraries(montage_probe PRIVATE dune_core)
add_executable(bookflow_probe EXCLUDE_FROM_ALL tools/bookflow_probe.c)
target_link_libraries(bookflow_probe PRIVATE dune_core)
add_executable(storyscript_probe EXCLUDE_FROM_ALL tools/storyscript_probe.c)
target_link_libraries(storyscript_probe PRIVATE dune_core)
add_executable(globe_load_probe EXCLUDE_FROM_ALL tools/globe_load_probe.c)
target_link_libraries(globe_load_probe PRIVATE dune_core)
add_executable(room_panel_probe EXCLUDE_FROM_ALL tools/room_panel_probe.c)
target_link_libraries(room_panel_probe PRIVATE dune_core)
add_executable(sheet_probe EXCLUDE_FROM_ALL tools/sheet_probe.c)
target_link_libraries(sheet_probe PRIVATE dune_core)

add_executable(victory_test EXCLUDE_FROM_ALL tests/victory.c)
target_link_libraries(victory_test PRIVATE dune_core)

enable_testing()
foreach(test IN ITEMS decode sprite init scenes zoom text variant book map state dialogue actors location timegame travel economy flight flight_clock harvester
             troops mirror messages console transmission menu_motion cursor joystick pointer ship_sequence globe globe_zoom events combat music story finale ecology trade
             visions danger campaign effects mixer slots assault intro battle route adlib fm transition)
  add_executable(${test}_test tests/${test}.c)
  target_link_libraries(${test}_test PRIVATE dune_core)
  add_test(NAME ${test} COMMAND ${test}_test WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
endforeach()

# The probe compiles the same interpreter with observations at the scan
# boundary. The native game and both regular campaign tests omit them.
add_executable(campaign_probe EXCLUDE_FROM_ALL tests/campaign.c tools/campaign_probe.c src/dialogue.c)
target_compile_definitions(campaign_probe PRIVATE DUNE_CAMPAIGN_TRACE)
target_link_libraries(campaign_probe PRIVATE dune_core)

add_test(NAME sunset COMMAND campaign_test --sunset WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

# Explicit opt-in target. Building the game itself needs no Python or emulator.
add_custom_target(check_dos
  COMMAND python tools/check_credits.py "$<TARGET_FILE:scenes_test>"
  COMMAND python tools/check_queue.py "$<TARGET_FILE:messages_test>"
  COMMAND python tools/check_ship_sequence.py "$<TARGET_FILE:ship_sequence_test>"
  COMMAND python tools/check_cursor.py "$<TARGET_FILE:cursor_test>"
  COMMAND python tools/check_joystick.py "$<TARGET_FILE:joystick_test>"
  COMMAND python tools/check_pointer.py "$<TARGET_FILE:pointer_test>"
  COMMAND python tools/check_menu_motion.py "$<TARGET_FILE:menu_motion_test>"
  COMMAND python tools/check_book.py "$<TARGET_FILE:book_test>"
  COMMAND python tools/check_variant.py "$<TARGET_FILE:variant_test>"
  COMMAND python tools/check_console.py "$<TARGET_FILE:console_test>"
  COMMAND python tools/check_shipment.py "$<TARGET_FILE:messages_test>"
  COMMAND python tools/check_scene_fade.py "$<TARGET_FILE:finale_test>"
  COMMAND python tools/check_movie_clock.py "$<TARGET_FILE:events_test>" "$<TARGET_FILE:finale_test>"
  COMMAND python tools/check_zoom.py "$<TARGET_FILE:zoom_test>"
  COMMAND python tools/check_sprite.py "$<TARGET_FILE:sprite_test>"
  COMMAND python tools/check_wait.py "$<TARGET_FILE:timegame_test>"
  COMMAND python tools/check_economy.py "$<TARGET_FILE:economy_test>"
  COMMAND python tools/check_victory.py "$<TARGET_FILE:victory_test>"
  COMMAND python tools/check_story.py "$<TARGET_FILE:story_test>"
  COMMAND python tools/check_arrival.py "$<TARGET_FILE:arrival_probe>"
  COMMAND python tools/check_panel.py "$<TARGET_FILE:panel_probe>"
  COMMAND python tools/check_clock.py "$<TARGET_FILE:clock_probe>"
  COMMAND python tools/check_pause.py "$<TARGET_FILE:pause_probe>"
  COMMAND python tools/check_text.py "$<TARGET_FILE:text_probe>"
  COMMAND python tools/check_hud.py "$<TARGET_FILE:hud_probe>"
  COMMAND python tools/check_hover.py "$<TARGET_FILE:hover_probe>"
  COMMAND python tools/check_ripple.py "$<TARGET_FILE:ripple_probe>"
  COMMAND python tools/check_location.py "$<TARGET_FILE:room_probe>"
  COMMAND python tools/check_room.py "$<TARGET_FILE:room_probe>"
  COMMAND python tools/check_movement.py "$<TARGET_FILE:actors_test>" "$<TARGET_FILE:location_test>"
  COMMAND python tools/check_campaign.py "$<TARGET_FILE:campaign_probe>" "$<TARGET_FILE:trade_test>"
  COMMAND python tools/gen_tables.py --check
  COMMAND python tools/check_dos.py "$<TARGET_FILE:dos_probe>"
  COMMAND python tools/check_portrait.py "$<TARGET_FILE:portrait_probe>"
  COMMAND python tools/check_actors.py "$<TARGET_FILE:actors_test>"
  COMMAND python tools/check_caption.py "$<TARGET_FILE:text_test>"
  COMMAND python tools/check_travel.py "$<TARGET_FILE:travel_test>" "$<TARGET_FILE:launch_probe>"
  COMMAND python tools/check_cockpit.py "$<TARGET_FILE:flight_test>"
  COMMAND python tools/check_harvester.py "$<TARGET_FILE:harvester_test>"
  COMMAND python tools/check_harvester.py --callback "$<TARGET_FILE:harvester_probe>"
  COMMAND python tools/check_ride.py "$<TARGET_FILE:flight_test>" --clock "$<TARGET_FILE:flight_clock_test>"
  COMMAND python tools/check_attack.py "$<TARGET_FILE:battle_test>"
  COMMAND python tools/check_speech.py "$<TARGET_FILE:text_test>"
  COMMAND python tools/check_mirror.py "$<TARGET_FILE:mirror_test>"
  COMMAND python tools/check_map.py "$<TARGET_FILE:map_test>"
  COMMAND python tools/check_globe_pick.py "$<TARGET_FILE:globe_test>"
  COMMAND python tools/check_globe_zoom.py "$<TARGET_FILE:globe_zoom_test>"
  COMMAND python tools/check_results.py "$<TARGET_FILE:globe_test>"
  COMMAND python tools/check_reports.py "$<TARGET_FILE:map_test>"
  COMMAND python tools/check_music.py "$<TARGET_FILE:music_test>"
  COMMAND python tools/check_mixer.py "$<TARGET_FILE:mixer_test>"
  COMMAND python tools/check_transition.py "$<TARGET_FILE:transition_test>"
  COMMAND python tools/check_prologue.py "$<TARGET_FILE:intro_test>"
  COMMAND python tools/check_start.py "$<TARGET_FILE:start_probe>"
  COMMAND python tools/check_archive.py "$<TARGET_FILE:archive_probe>"
  COMMAND python tools/check_hnm.py "$<TARGET_FILE:decode_test>" --scenes "$<TARGET_FILE:scenes_test>"
  COMMAND python tools/check_ui.py "$<TARGET_FILE:ui_probe>"
  COMMAND python tools/check_sim.py "$<TARGET_FILE:sim_probe>"
  COMMAND python tools/check_flow.py "$<TARGET_FILE:flow_probe>"
  COMMAND python tools/check_course.py "$<TARGET_FILE:course_probe>"
  COMMAND python tools/check_play.py "$<TARGET_FILE:play_probe>"
  COMMAND python tools/check_talk.py "$<TARGET_FILE:talk_probe>"
  COMMAND python tools/check_stream.py "$<TARGET_FILE:stream_probe>"
  COMMAND python tools/check_flight_stream.py "$<TARGET_FILE:flight_stream_probe>"
  COMMAND python tools/check_film.py "$<TARGET_FILE:film_probe>"
  COMMAND python tools/check_event_film.py "$<TARGET_FILE:event_film_probe>"
  COMMAND python tools/check_flight_course.py "$<TARGET_FILE:flight_course_probe>"
  COMMAND python tools/check_resource.py "$<TARGET_FILE:resource_probe>"
  COMMAND python tools/check_visions.py "$<TARGET_FILE:visions_probe>"
  COMMAND python tools/check_intro_stills.py "$<TARGET_FILE:intro_probe>"
  COMMAND python tools/check_roomdraw.py "$<TARGET_FILE:roomdraw_probe>" "$<TARGET_FILE:room_probe>"
  COMMAND python tools/check_viewchange.py "$<TARGET_FILE:viewchange_probe>"
  COMMAND python tools/check_viewfx.py "$<TARGET_FILE:viewfx_probe>"
  COMMAND python tools/check_waits.py "$<TARGET_FILE:waits_probe>"
  COMMAND python tools/check_saves.py "$<TARGET_FILE:saves_probe>"
  COMMAND python tools/check_mapflow.py "$<TARGET_FILE:mapflow_probe>"
  COMMAND python tools/check_report.py "$<TARGET_FILE:report_probe>"
  COMMAND python tools/check_r3map.py "$<TARGET_FILE:r3map_probe>"
  COMMAND python tools/check_toggle.py "$<TARGET_FILE:toggle_probe>"
  COMMAND python tools/check_eventloop.py "$<TARGET_FILE:eventloop_probe>"
  COMMAND python tools/check_commroom.py "$<TARGET_FILE:commroom_probe>"
  COMMAND python tools/check_scenemenu.py "$<TARGET_FILE:scenemenu_probe>"
  COMMAND python tools/check_poll.py "$<TARGET_FILE:poll_probe>"
  COMMAND python tools/check_delivery.py "$<TARGET_FILE:shipment_probe>"
  COMMAND python tools/check_signal.py "$<TARGET_FILE:signal_probe>"
  COMMAND python tools/check_chiefreport.py "$<TARGET_FILE:chiefreport_probe>"
  COMMAND python tools/check_mappopup.py "$<TARGET_FILE:mappopup_probe>"
  COMMAND python tools/check_picker.py "$<TARGET_FILE:picker_probe>"
  COMMAND python tools/check_cabin.py "$<TARGET_FILE:cabin_probe>"
  COMMAND python tools/check_flightdraw.py "$<TARGET_FILE:flightdraw_probe>"
  COMMAND python tools/check_page.py "$<TARGET_FILE:page_probe>"
  COMMAND python tools/check_simcall.py "$<TARGET_FILE:simcall_probe>"
  COMMAND python tools/check_cutscene.py "$<TARGET_FILE:cutscene_probe>" "$<TARGET_FILE:credit_probe>"
  COMMAND python tools/check_uicall.py "$<TARGET_FILE:uicall_probe>"
  COMMAND python tools/check_devcall.py "$<TARGET_FILE:devcall_probe>"
  COMMAND python tools/check_musiccall.py "$<TARGET_FILE:musiccall_probe>"
  COMMAND python tools/check_prologue_run.py "$<TARGET_FILE:prologue_probe>"
  COMMAND python tools/check_ending.py "$<TARGET_FILE:ending_probe>"
  COMMAND python tools/check_talkflow.py "$<TARGET_FILE:talkflow_probe>"
  COMMAND python tools/check_reaction.py "$<TARGET_FILE:reaction_probe>"
  COMMAND python tools/check_present.py "$<TARGET_FILE:present_probe>"
  COMMAND python tools/check_montage.py "$<TARGET_FILE:montage_probe>"
  COMMAND python tools/check_bookflow.py "$<TARGET_FILE:bookflow_probe>"
  COMMAND python tools/check_storyscript.py "$<TARGET_FILE:storyscript_probe>"
  COMMAND python tools/check_soundcall.py "$<TARGET_FILE:soundcall_probe>"
  COMMAND python tools/check_voicecall.py "$<TARGET_FILE:voicecall_probe>"
  COMMAND python tools/check_backdrop.py "$<TARGET_FILE:backdrop_probe>"
  COMMAND python tools/check_bookclip.py "$<TARGET_FILE:bookclip_probe>"
  COMMAND python tools/check_drawtrans.py "$<TARGET_FILE:drawtrans_probe>"
  COMMAND python tools/check_reportfx.py "$<TARGET_FILE:reportfx_probe>"
  COMMAND python tools/check_backdropfx.py "$<TARGET_FILE:backdropfx_probe>"
  COMMAND python tools/check_creditstimer.py "$<TARGET_FILE:creditstimer_probe>"
  COMMAND python tools/check_startcall.py "$<TARGET_FILE:startcall_probe>"
  COMMAND python tools/check_initcall.py "$<TARGET_FILE:initcall_probe>"
  COMMAND python tools/check_dialoguecall.py "$<TARGET_FILE:dialoguecall_probe>"
  COMMAND python tools/check_dialogue.py "$<TARGET_FILE:dialogue_probe>"
  COMMAND python tools/check_phrase.py "$<TARGET_FILE:phrase_probe>"
  COMMAND python tools/check_phrase188.py "$<TARGET_FILE:phrase188_probe>"
  COMMAND python tools/check_defeatcall.py "$<TARGET_FILE:defeatcall_probe>"
  COMMAND python tools/check_globe_load.py "$<TARGET_FILE:globe_load_probe>"
  COMMAND python tools/check_room_panel.py "$<TARGET_FILE:room_panel_probe>"
  COMMAND python tools/check_sheet.py "$<TARGET_FILE:sheet_probe>"
  DEPENDS cursor_test joystick_test pointer_test book_test menu_motion_test variant_test ship_sequence_test console_test globe_test globe_zoom_test messages_test ripple_probe arrival_probe panel_probe clock_probe pause_probe text_probe hud_probe hover_probe room_probe location_test trade_test story_test campaign_probe music_test flight_clock_test decode_test scenes_test events_test finale_test zoom_test dos_probe timegame_test economy_test victory_test sprite_test actors_test text_test travel_test flight_test harvester_test battle_test mirror_test map_test mixer_test transition_test intro_test start_probe portrait_probe archive_probe
  DEPENDS ui_probe
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  VERBATIM)
add_dependencies(check_dos sim_probe)
add_dependencies(check_dos flow_probe)
add_dependencies(check_dos course_probe)
add_dependencies(check_dos play_probe)
add_dependencies(check_dos talk_probe)
add_dependencies(check_dos stream_probe)
add_dependencies(check_dos flight_stream_probe)
add_dependencies(check_dos film_probe)
add_dependencies(check_dos event_film_probe)
add_dependencies(check_dos flight_course_probe)
add_dependencies(check_dos resource_probe)
add_dependencies(check_dos visions_probe)
add_dependencies(check_dos intro_probe)
add_dependencies(check_dos roomdraw_probe)
add_dependencies(check_dos viewchange_probe)
add_dependencies(check_dos viewfx_probe)
add_dependencies(check_dos waits_probe)
add_dependencies(check_dos saves_probe)
add_dependencies(check_dos mapflow_probe)
add_dependencies(check_dos report_probe)
add_dependencies(check_dos r3map_probe)
add_dependencies(check_dos toggle_probe)
add_dependencies(check_dos eventloop_probe)
add_dependencies(check_dos commroom_probe)
add_dependencies(check_dos scenemenu_probe)
add_dependencies(check_dos poll_probe)
add_dependencies(check_dos shipment_probe)
add_dependencies(check_dos signal_probe)
add_dependencies(check_dos chiefreport_probe)
add_dependencies(check_dos mappopup_probe)
add_dependencies(check_dos picker_probe)
add_dependencies(check_dos cabin_probe)
add_dependencies(check_dos flightdraw_probe)
add_dependencies(check_dos page_probe)
add_dependencies(check_dos simcall_probe)
add_dependencies(check_dos cutscene_probe)
add_dependencies(check_dos credit_probe)
add_dependencies(check_dos uicall_probe)
add_dependencies(check_dos devcall_probe)
add_dependencies(check_dos musiccall_probe)
add_dependencies(check_dos prologue_probe)
add_dependencies(check_dos ending_probe)
add_dependencies(check_dos launch_probe)
add_dependencies(check_dos talkflow_probe)
add_dependencies(check_dos reaction_probe)
add_dependencies(check_dos present_probe)
add_dependencies(check_dos montage_probe)
add_dependencies(check_dos bookflow_probe)
add_dependencies(check_dos storyscript_probe)
add_dependencies(check_dos soundcall_probe)
add_dependencies(check_dos voicecall_probe)
add_dependencies(check_dos backdrop_probe)
add_dependencies(check_dos bookclip_probe)
add_dependencies(check_dos drawtrans_probe)
add_dependencies(check_dos reportfx_probe)
add_dependencies(check_dos backdropfx_probe)
add_dependencies(check_dos creditstimer_probe)
add_dependencies(check_dos startcall_probe)
add_dependencies(check_dos initcall_probe)
add_dependencies(check_dos dialoguecall_probe)
add_dependencies(check_dos dialogue_probe)
add_dependencies(check_dos phrase_probe)
add_dependencies(check_dos phrase188_probe)
add_dependencies(check_dos defeatcall_probe)
add_dependencies(check_dos harvester_probe)
add_dependencies(check_dos globe_load_probe)
add_dependencies(check_dos room_panel_probe)
add_dependencies(check_dos sheet_probe)

if(WIN32)
  add_executable(waveout_test tests/waveout.c src/audio_win.c src/fm_win.c)
  target_link_libraries(waveout_test PRIVATE dune_core winmm)
  add_test(NAME waveout COMMAND waveout_test WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  add_executable(data_image_test tests/data_image.c)
  target_link_libraries(data_image_test PRIVATE dune_core)
  add_test(NAME data_image COMMAND data_image_test WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
  set_tests_properties(data_image PROPERTIES SKIP_RETURN_CODE 77)
  set_tests_properties(waveout PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 20)
  enable_language(RC)
  add_executable(dune WIN32 src/win32.c src/input_win.c src/map_zoom_win.c src/audio_win.c src/fm_win.c src/dune.rc)
  target_link_libraries(dune PRIVATE dune_core winmm gdi32 user32 comdlg32)
  add_executable(window_campaign_test tests/window_campaign.c src/win32.c src/input_win.c src/map_zoom_win.c src/audio_win.c src/fm_win.c)
  target_compile_definitions(window_campaign_test PRIVATE DUNE_WINDOW_TEST)
  target_link_libraries(window_campaign_test PRIVATE dune_core winmm gdi32 user32 comdlg32)
  # The window tests open DUNE.DAT from the current directory, as DOS does.
  add_test(NAME window_campaign COMMAND window_campaign_test WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/data")
  set_tests_properties(window_campaign PROPERTIES TIMEOUT 300)
  add_executable(window_audio_test tests/window_audio.c src/win32.c src/input_win.c src/map_zoom_win.c src/fm_win.c)
  target_compile_definitions(window_audio_test PRIVATE DUNE_WINDOW_TEST DUNE_AUDIO_TEST)
  target_link_libraries(window_audio_test PRIVATE dune_core winmm gdi32 user32 comdlg32)
  add_test(NAME window_audio COMMAND window_audio_test)
  set_tests_properties(window_audio PROPERTIES TIMEOUT 15 WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/data")
  add_test(NAME window COMMAND dune --smoke-test WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/data")
  set_tests_properties(window PROPERTIES TIMEOUT 15)
endif()
