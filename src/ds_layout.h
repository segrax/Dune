#ifndef DUNE_DS_LAYOUT_H
#define DUNE_DS_LAYOUT_H

#include "world.h"

/* DS:1261..3CBB of DNCDPRG.EXE (CD 3.7), the tables after World as DOS
   lays them out. The game does not use this record: tools/gen_tables.py
   reads it to write the tables (tables.c) and the interface state
   (ui_image, startup.c) from the EXE, and dos_image.c to put the bytes
   back where DOS has them. */
#pragma pack(push,1)
typedef struct {
    RoomLink room_links[71];
    uint16_t room_graphs[49];
    BytePoint palace_markers[11];
    uint8_t reserved_143c[17];
    uint8_t palace_home_rooms[9];
    /* 145E, the step 18831 adds to the map centre, shares its first
       word with the fifth walking step. Up, right, down, left. */
    union {
        WalkingStep walking_steps[5];
        struct {
            uint16_t reserved_1456[4];
            MapScroll map_scroll_steps[4];
        };
    };
    uint16_t phase_duration;
    uint16_t reserved_1470[9];
    PanelBounds strategy_bounds;
    uint16_t reserved_148a[9];
    PanelBounds destination_bounds;
    uint16_t reserved_14a4[8];
    SpritePlacement cockpit_panels[2];
    uint16_t reserved_14c0[4];
    SpritePlacement console_panels[3];
    uint16_t console_end;
    uint16_t reserved_14dc[18];
    SpritePlacement sunrise_sprites[6];
    uint16_t sunrise_end;
    SpritePlacement paul_backdrop[3];
    uint16_t paul_backdrop_end;
    SpritePlacement baron_backdrop[3];
    uint16_t baron_backdrop_end;
    SpritePlacement feyd_backdrop[2];
    uint16_t feyd_backdrop_end;
    SpritePlacement feyd_foreground[6];
    uint16_t feyd_foreground_end;
    uint16_t reserved_1582[8];
    uint8_t attack_origins[16];
    uint8_t attack_paths[8];
    uint16_t reserved_15aa[4];
    SpritePlacement shipment_frames[30];
    uint16_t reserved_1666;
    PanelBounds site_popup;
    uint16_t reserved_1670;
    MapSlot map_slots[16];
    /* Sequence offsets address variable-length triples interleaved
       with the task lookup tables. */
    union {
        uint8_t marker_data[0x18bf-0x1692];
        struct {
            uint16_t reserved_1692[18];
            uint16_t idle_markers[16];
            uint8_t reserved_16d6[198];
            uint16_t task_markers[16];
        };
    };
    uint16_t moving_markers[4][4];
    uint8_t reserved_18df[30];
    uint8_t focus_ring[25];
    uint8_t distant_focus_ring[25];
    uint8_t gear_sprites[7];
    uint16_t reserved_1936[15];
    uint8_t selected_troop;
    uint8_t summary_troop;
    uint8_t reserved_1956[10];
    ExteriorLandmark landmark;
    uint8_t reserved_196c;
    uint8_t landmark_sprites[5];
    uint8_t exteriors[5];
    uint8_t exterior_count[5];
    uint16_t globe_longitude;
    int16_t globe_latitude;
    uint16_t overview_longitude;
    int16_t overview_latitude;
    PortraitGesture gestures[28];
    uint8_t reserved_1a9c[2];
    /* 1A9E dune map, 1AAC dispatch inset, 1ABA palace plan, 1AC8 flight
       destination and 1AD6 mixer. */
    InputHandlers map_input, inset_input, plan_input, destination_input, mixer_input;
    /* 1D6B7 scans the 24 items from hud_items to book_clip_item. */
    uint16_t hud_item_count;
    union {
        PanelControl panel_items[24]; /* 1AE6, stride 0Eh */
        struct {
            PanelControl hud_items[7];
            PanelControl command_rows[5];
            DirectionPanel active_panel;
            PanelControl caption, portrait, viewport;
            PanelControl companion_slots[2];
            PanelControl book_clip_item; /* 1C28; flags 1C30, handler B1EE */
        };
    };
    /* 1C36 room (1D75A), 1C46 globe (1D7B2, from draw_globe_screen
       1B83E), 1C56 book (1D7AD, from 1AF26) and 1C66 map (1D792).
       1D795 copies each pair into hud_items. */
    PanelState panel_states[4][4];
    DirectionPanel room_panel, destination_panel;
    DirectionPanel empty_panel, steering_panel;
    DirectionPanel globe_panel;
    DirectionPanel book_panel;
    uint16_t reserved_1e6e[8];
    ClockIcon clock_positions[16][2];
    PanelBounds clock_clip;
    uint16_t reserved_1f06[4];
    MenuHeader room_menu_header; /* 1F0E */
    /* 12EFB and 12EDA fill it up to the zero word before 1F7E. */
    MenuEntry active_menu[27];
    uint16_t room_menu_end;
    MenuHeader conversation_header; /* 1F7E */
    MenuEntry conversation_menu[4];
    uint16_t conversation_end;
    /* 1F92: a companion's sighting in flight (1355C, close 197CF): FCh,
       Continue (ADh, 1D2E2) and What? (95h, 19ED5). */
    MenuHeader sighting_header;
    MenuEntry sighting_menu[2];
    uint16_t sighting_end;
    /* 1F9E: a danger warning in flight (13579 with the companion, close
       197CF; 1365F without, What? disabled, close 14ABE): F8h, Change
       destination (58h, 1497A), Continue (AEh, 1D2E2) and What? (95h,
       19ED5). */
    MenuHeader danger_header;
    MenuEntry danger_menu[3];
    uint16_t danger_end;
    /* 11399 and 11392: the story scene menus (FC), Continue and What?
       (1707, 9ED5), then Continue alone. */
    MenuHeader scene_dialogue_header; /* 1FAE */
    MenuEntry scene_dialogue[2];
    uint16_t scene_dialogue_end;
    MenuHeader scene_header;          /* 1FBA */
    MenuEntry scene_menu;
    uint16_t scene_end;
    /* 1FC2: the senders that 1285C lists (78h plus the actor, 1290B),
       newest first, then Cancel (A3h, 129D4); FCh. */
    MenuHeader transmission_list_header;
    MenuEntry transmission_list[11];
    uint16_t transmission_list_end;
    /* 1FF2: an open transmission (1298B, close 12997): Disconnect (D9h,
       12993) and What? (9ED5); FBh. */
    MenuHeader transmission_header;
    MenuEntry transmission_menu[2];
    uint16_t transmission_end;
    /* 1FFE: the choice of a line's action 4 or 5 (1A252): Argue, Accept,
       Refuse (1241A, 12432, 12453 into 12496) and What? (9ED5). */
    MenuHeader choice_header;
    MenuEntry choice_menu[4];
    uint16_t choice_end;
    MenuHeader plan_header; /* 2012: palace plan (11944) and inventory (17CC6) */
    MenuEntry plan_menu;
    uint16_t plan_end;
    /* 201A: the mixer's music rows (1AC3A): Off (10Eh, 1AEAF), Relative
       (10Bh, 1AC6E), Order (10Ah, 1AC7E), Exit (BBh, 10E3E) and Back (A1h,
       1D2E2), which 1A3F0 installs with the close handler A541. */
    MenuHeader options_header;
    MenuEntry options_menu[5];
    uint16_t options_end;
    /* 2032: the book's topics (1AF58..1AF70) and Close (1B18B), which
       1AF40 installs with the close handler D917. */
    MenuHeader book_header;
    MenuEntry book_menu[5];
    uint16_t book_end;
    /* 204A: the globe's Map (1BC81), Results (1B96B, which 1B941 swaps
       for B2h/1B961), Load (1B29E), Save (1B28C) and Exit (10E3E). */
    MenuHeader globe_header;
    MenuEntry globe_menu[5];
    uint16_t globe_end;
    /* 2062: the highlighted instruction 1BC42 shows over the globe. */
    MenuHeader globe_hover_header;
    MenuEntry globe_hover;
    uint16_t globe_hover_end;
    /* 206A: the music order of 1AC7E (close D917): Sequential (10Dh,
       1AC97), Shuffle (10Ch, 1AC90) and Back (A3h, 1D2DF). */
    MenuHeader order_header;
    MenuEntry music_order_menu[3];
    uint16_t order_end;
    /* 207A: the save slots of 1B28C (close B2B3): FEh, Log 1 and Log 2
       (10Fh, 110h, B35A) and Cancel (A3h, 1D2E2). */
    MenuHeader save_header;
    MenuEntry save_menu[3];
    uint16_t save_end;
    /* 208A: the load slots of 1B29E (close B2B3): FEh, 10Fh..112h
       (B3B0) and Cancel (A3h, 1D2E2). */
    MenuHeader load_header;
    MenuEntry load_menu[5];
    uint16_t load_end;
    /* 20A2: the defeat menu of 10E2D (close 0F66): FFh, Restart (BAh,
       10E47), Load (B4h, 1B29E), Exit (BBh, 10E3E), What? (95h, 19ED5). */
    MenuHeader defeat_header;
    MenuEntry defeat_menu[4];
    uint16_t defeat_end;
    /* 20B6: the exit menu of 10E3E (close 0F66): F6h, Quit (B8h, 1003A)
       and Cancel (B9h, 1D2E2). */
    MenuHeader exit_header;
    MenuEntry exit_menu[2];
    uint16_t exit_end;
    /* 20C2: the palace mirror (10EFF, close 0EB9): FFh, Exit (BAh, 10E47),
       Load (B4h, 1B29E), Save (B3h, 1B28C), Options (BBh, 10E3E) and
       Back (9Dh, 10EB9). */
    MenuHeader mirror_header;
    MenuEntry mirror_menu[5];
    uint16_t mirror_end;
    /* 15FB0. Site popups: fly (59h, 150DB) and ride (5Ah, 150EA). */
    MenuHeader fly_site_header;
    MenuEntry fly_site_menu[2];
    uint16_t fly_site_end;
    MenuHeader ride_site_header;
    MenuEntry ride_site_menu[2];
    uint16_t ride_site_end;
    /* 18819 configure_strategy_map_commands. */
    MenuHeader strategy_header;
    MenuEntry strategy_menu[5];
    uint16_t strategy_end;
    /* 1780A. Chief report menus: in range, out of range and 214A. */
    MenuHeader chief_header;
    MenuEntry chief_menu[5];
    uint16_t chief_end;
    MenuHeader distant_chief_header;
    MenuEntry distant_chief_menu[2];
    uint16_t distant_chief_end;
    /* 1807F. The dispatch inset (Cancel only) and the prospector inset. */
    MenuHeader inset_header;
    MenuEntry inset_menu;
    uint16_t inset_end;
    MenuHeader prospector_inset_header;
    MenuEntry prospector_inset_menu[4];
    uint16_t prospector_inset_end;
    MenuHeader special_chief_header; /* 214A */
    MenuEntry special_chief_menu[3];
    uint16_t special_chief_end;
    /* 169B3. Occupation menus (F8): job 2, order groups 0..2 and job 5. */
    MenuHeader orders_job2_header;   /* 215A */
    MenuEntry orders_job2_menu[4];
    uint16_t orders_job2_end;
    MenuHeader orders_group0_header; /* 216E */
    MenuEntry orders_group0_menu[4];
    uint16_t orders_group0_end;
    MenuHeader orders_group1_header; /* 2182 */
    MenuEntry orders_group1_menu[5];
    uint16_t orders_group1_end;
    MenuHeader orders_job5_header;   /* 219A */
    MenuEntry orders_job5_menu[2];
    uint16_t orders_job5_end;
    MenuHeader orders_group2_header; /* 21A6 */
    MenuEntry orders_group2_menu[5];
    uint16_t orders_group2_end;
    MenuStackEntry menu_stack[7]; /* 21BE..21D9 */
    uint16_t menu_top;            /* 21DA: DS offset of the top entry */
    uint8_t reserved_21dc[28];
    /* 21F8..2207, the flight commands 12FD7 copies into 1F0E. */
    MenuEntry change_destination; /* 21F8: 58h, 1497A */
    MenuEntry skip_destination;   /* 21FC: A9h, 14FFB */
    MenuEntry back_to_start;      /* 2200: ACh, 150A5 */
    MenuEntry nearest_place;      /* 2204: AAh, 150C4 */
    uint8_t reserved_2208[24];
    uint16_t scene_table;         /* 2220: 1FAE or 1FBA, for 12EBF */
    uint8_t companion_timer[2];
    uint16_t balloon_layouts[12]; /* 2224, 222C, 2234 */
    uint16_t reserved_223c[8];
    TextBox obituary_text;
    PanelBounds obituary_frame;
    uint8_t obituary_border, obituary_fill, reserved_225e;
    uint8_t defeat_portraits[6];
    uint8_t reserved_2265[10];
    BytePoint console_senders[3]; /* 225D + 2 * actor, actors 9..11 */
    uint8_t reserved_2275[8];
    uint8_t opening;
    uint8_t reserved_227e[2];
    uint8_t sky_cycle[16];
    CourtPose court_poses[2];
    uint8_t reserved_22a0[6];
    uint16_t portrait_id;
    union {
        uint8_t balloon_left[18];
        struct {
            uint8_t reserved_22a8[17];
            Point troop_crop[4]; /* FRM1..3, HARK */
        };
    };
    uint8_t reserved_22c9[26];
    uint8_t sky_fade_mode; /* 22E3 */
    SpritePlacement hint_frame;
    uint16_t hint_end;
    PanelBounds hint_bounds, hint_view;
    uint8_t reserved_22fc[266];
    uint16_t book_page;
    uint16_t reserved_2408[15];
    uint8_t clip_keys[24];
    uint16_t book_clip;
    uint16_t reserved_2440[4];
    PanelBounds globe_bounds;
    uint16_t reserved_2450[8];
    int16_t globe_tilt;
    uint16_t reserved_2462[16];
    TextPlacement results_headings[2];
    uint16_t headings_end;
    TextPlacement results_label_places[11];
    uint16_t results_end;
    Point results_bars[6];
    SpritePlacement results_frame[2];
    uint16_t frame_end;
    uint8_t reserved_2514[6];
    char day_suffix[7][4][2];
    uint8_t reserved_2552[16];
    InputHandlers globe_input;  /* 2562 */
    uint16_t input_handlers;    /* 2570: DS offset of the active record */
    InputHandlers idle_input;   /* 2572, installed by 1D95B */
    uint8_t reserved_2580[2];
    uint16_t cursor_shape;      /* 2582: DS offset of the cursor in cursor_shapes */
    CursorShape cursor_shapes[6];
    uint16_t reserved_271c[54];
    uint8_t time_paused;
    uint8_t zoom_long[5], zoom_short[4], zoom_chani[8];
    Point zoom_half[7], zoom_center[17];
    PanelBounds mouth_bounds[17];
    uint16_t cue_ticks, cue_fraction; /* 2882h, 2884h: 1A87E, per 1A7C2 cue */
    PanelBounds mixer_bounds;
    MixerControl volume[3];
    MixerControl pan[3];
    uint8_t mixer_control;
    PanelBounds preview_bounds;
    PanelBounds language_bounds;
    uint8_t language_rows[13];
    uint8_t language_order[11];
    uint8_t captions;
    uint8_t saved_captions;
    uint8_t reserved_28e9[89];
    uint8_t map_options;
    uint8_t audio_flags;
    uint8_t reserved_2944[11];
    /* The DUNE.DAT directory (resource_files and movie_files in tables.c):
       two header bytes and a NUL-terminated name per entry, found through
       the offsets of each entry. */
    uint8_t resource_names[0x31ff-0x294f];
    uint16_t resource_offsets[210];
    uint16_t movie_offsets[37];
    uint8_t movie_names[0x35a6-0x33ed];
    uint8_t reserved_35a6[2];
    uint16_t narration_cues[61];
    uint8_t reserved_3622[2];
    char memory_messages[144];
    char missing_file_message[29];
    uint8_t music_names[0x375c-0x36d1]; /* resources A5h..AEh */
    uint8_t music_cues[15];
    uint8_t effect_names[100];          /* resources AFh..B8h, 1ABE9 */
    uint8_t frequency_name[11];         /* resource B9h */
    char voice_name[15];
    char data_name[9];
    char patch_name[7];
    uint8_t reserved_37f9[1];
    uint8_t playlist[10];
    uint8_t original_playlist[10];
    uint8_t reserved_380e[2];
    uint8_t music_mode;
    uint8_t reserved_3811[151];
    uint8_t save_template[13];
    uint8_t reserved_38b5[1031];
} DosTables;
#pragma pack(pop)

_Static_assert(offsetof(DosTables,scene_dialogue)==0x1fb0-0x1261 &&
               offsetof(DosTables,scene_menu)==0x1fbc-0x1261 &&
               offsetof(DosTables,transmission_list_header)==0x1fc2-0x1261 &&
               offsetof(DosTables,transmission_header)==0x1ff2-0x1261 &&
               offsetof(DosTables,transmission_menu)==0x1ff4-0x1261 &&
               offsetof(DosTables,mirror_header)==0x20c2-0x1261 &&
               offsetof(DosTables,mirror_menu)==0x20c4-0x1261 &&
               offsetof(DosTables,options_header)==0x201a-0x1261 &&
               offsetof(DosTables,options_menu)==0x201c-0x1261 &&
               offsetof(DosTables,order_header)==0x206a-0x1261 &&
               offsetof(DosTables,music_order_menu)==0x206c-0x1261 &&
               offsetof(DosTables,globe_header)==0x204a-0x1261 &&
               offsetof(DosTables,globe_menu)==0x204c-0x1261 &&
               offsetof(DosTables,globe_hover_header)==0x2062-0x1261 &&
               offsetof(DosTables,globe_hover)==0x2064-0x1261 &&
               offsetof(DosTables,save_header)==0x207a-0x1261 &&
               offsetof(DosTables,save_menu)==0x207c-0x1261 &&
               offsetof(DosTables,load_header)==0x208a-0x1261 &&
               offsetof(DosTables,load_menu)==0x208c-0x1261 &&
               offsetof(DosTables,defeat_header)==0x20a2-0x1261 &&
               offsetof(DosTables,defeat_menu)==0x20a4-0x1261 &&
               offsetof(DosTables,exit_header)==0x20b6-0x1261 &&
               offsetof(DosTables,exit_menu)==0x20b8-0x1261, "CD mixer menus");
_Static_assert(offsetof(DosTables,console_panels)==0x14c8-0x1261 &&
               offsetof(DosTables,console_senders)==0x226f-0x1261 &&
               offsetof(DosTables,sunrise_sprites)==0x1500-0x1261 &&
               offsetof(DosTables,task_markers)==0x179c-0x1261 &&
               offsetof(DosTables,gear_sprites)==0x192f-0x1261 &&
               offsetof(DosTables,obituary_text)==0x224c-0x1261 &&
               offsetof(DosTables,defeat_portraits)==0x225f-0x1261 &&
               offsetof(DosTables,hint_view)==0x22f4-0x1261, "CD artwork tables");
_Static_assert(sizeof(DosTables)==0x3cbc-0x1261, "CD startup tables");
_Static_assert(offsetof(DosTables,hud_items)==0x1ae6-0x1261 &&
               offsetof(DosTables,panel_states)==0x1c36-0x1261 &&
               offsetof(DosTables,command_rows)==0x1b48-0x1261 &&
               offsetof(DosTables,companion_slots)==0x1c0c-0x1261 &&
               offsetof(DosTables,companion_timer)==0x2222-0x1261 &&
               offsetof(DosTables,room_panel)==0x1c76-0x1261 &&
               offsetof(DosTables,destination_panel)==0x1cca-0x1261 &&
               offsetof(DosTables,steering_panel)==0x1d72-0x1261 &&
               offsetof(DosTables,map_scroll_steps)==0x145e-0x1261 &&
               offsetof(DosTables,phase_duration)==0x146e-0x1261, "CD direction panels");
_Static_assert(offsetof(DosTables,mouth_bounds)==0x27fa-0x1261,
               "CD portrait mouth rectangles");
_Static_assert(offsetof(DosTables,map_input)==0x1a9e-0x1261 &&
               offsetof(DosTables,inset_input)==0x1aac-0x1261 &&
               offsetof(DosTables,plan_input)==0x1aba-0x1261 &&
               offsetof(DosTables,mixer_input)==0x1ad6-0x1261 &&
               offsetof(DosTables,hud_item_count)==0x1ae4-0x1261 &&
               offsetof(DosTables,caption)==0x1be2-0x1261 &&
               offsetof(DosTables,viewport)==0x1bfe-0x1261 &&
               offsetof(DosTables,book_clip_item)==0x1c28-0x1261 &&
               sizeof(InputHandlers)==14 && sizeof(MenuEntry)==4 &&
               sizeof(MenuHeader)==2 && sizeof(MenuStackEntry)==4, "CD input records");
_Static_assert(offsetof(DosTables,room_menu_header)==0x1f0e-0x1261 &&
               offsetof(DosTables,active_menu)==0x1f10-0x1261 &&
               offsetof(DosTables,conversation_header)==0x1f7e-0x1261 &&
               offsetof(DosTables,choice_header)==0x1ffe-0x1261 &&
               offsetof(DosTables,plan_header)==0x2012-0x1261 &&
               offsetof(DosTables,options_header)==0x201a-0x1261 &&
               offsetof(DosTables,book_header)==0x2032-0x1261 &&
               offsetof(DosTables,book_menu)==0x2034-0x1261 &&
               offsetof(DosTables,fly_site_header)==0x20da-0x1261 &&
               offsetof(DosTables,ride_site_header)==0x20e6-0x1261 &&
               offsetof(DosTables,strategy_header)==0x20f2-0x1261 &&
               offsetof(DosTables,chief_header)==0x210a-0x1261 &&
               offsetof(DosTables,distant_chief_header)==0x2122-0x1261 &&
               offsetof(DosTables,inset_header)==0x212e-0x1261 &&
               offsetof(DosTables,prospector_inset_header)==0x2136-0x1261 &&
               offsetof(DosTables,special_chief_header)==0x214a-0x1261 &&
               offsetof(DosTables,orders_job2_header)==0x215a-0x1261 &&
               offsetof(DosTables,orders_group0_header)==0x216e-0x1261 &&
               offsetof(DosTables,orders_group1_header)==0x2182-0x1261 &&
               offsetof(DosTables,orders_job5_header)==0x219a-0x1261 &&
               offsetof(DosTables,orders_group2_header)==0x21a6-0x1261 &&
               offsetof(DosTables,menu_stack)==0x21be-0x1261 &&
               offsetof(DosTables,menu_top)==0x21da-0x1261 &&
               offsetof(DosTables,change_destination)==0x21f8-0x1261 &&
               offsetof(DosTables,skip_destination)==0x21fc-0x1261 &&
               offsetof(DosTables,back_to_start)==0x2200-0x1261 &&
               offsetof(DosTables,nearest_place)==0x2204-0x1261 &&
               offsetof(DosTables,sighting_header)==0x1f92-0x1261 &&
               offsetof(DosTables,danger_header)==0x1f9e-0x1261 &&
               offsetof(DosTables,scene_dialogue_header)==0x1fae-0x1261 &&
               offsetof(DosTables,scene_header)==0x1fba-0x1261 &&
               offsetof(DosTables,scene_table)==0x2220-0x1261, "CD command menus");
_Static_assert(offsetof(DosTables,globe_input)==0x2562-0x1261 &&
               offsetof(DosTables,input_handlers)==0x2570-0x1261 &&
               offsetof(DosTables,idle_input)==0x2572-0x1261 &&
               offsetof(DosTables,cursor_shape)==0x2582-0x1261 &&
               offsetof(DosTables,cursor_shapes)==0x2584-0x1261, "CD handler selector");

#endif
