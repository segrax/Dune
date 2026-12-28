#ifndef DUNE_WORLD_H
#define DUNE_WORLD_H

#include "cursor.h"
#include "pointer.h"
#include <stddef.h>
#include <stdint.h>

/* CD 3.7 stores little-endian records without alignment padding.
   Only World and the mutable dialogue script are part of a game save. */
#pragma pack(push,1)
typedef struct {
    uint8_t region, name;
    uint16_t longitude;
    int16_t latitude;
    uint16_t tile;
    uint8_t type, first_troop, flags, discovery;
    uint16_t ecology_longitude;
    int8_t ecology_latitude;
    uint8_t growth;
    uint8_t map_region, area, spice, water;
    uint8_t equipment[7], vegetation;
} Site;

typedef struct {
    uint8_t id, next, slot, task;
    uint16_t location, longitude;
    int16_t latitude;
    uint16_t started, destination, amount;
    uint8_t flags, progress, terrain, status, last_day, morale;
    uint8_t skill[3], gear, population;
} Troop;

typedef struct {
    uint8_t room, type, mode, site;
    uint16_t callback, reserved, joined, left;
    uint8_t state, action, id, flags;
} Actor;

typedef struct {
    uint8_t region, reputation, flags, last_visit;
    uint8_t inventory[10];
    uint16_t debt;
    uint8_t credit_day;
} Merchant;

typedef struct { uint16_t distance, site; uint8_t octant; } NearestSite;

/* DS:2584, read by 1DC6A: hotspot, then 16 AND and 16 XOR mask rows. */
typedef struct {
    uint16_t hot_x, hot_y;
    uint16_t and_mask[16], xor_mask[16];
} CursorShape;

enum { CURSOR_SHAPES_BASE=0x2584 };

/* DS:1E7E: where the two clock icons sit, per game phase (11A34). */
typedef struct { int16_t x, y; } ClockIcon;
typedef struct { uint8_t x, y; } BytePoint;
typedef struct { uint16_t x, y; } Point;
typedef struct { int16_t longitude, latitude; } MapScroll;
typedef struct { int8_t dx, dy; } MapSlot;
typedef struct { uint16_t x, y, width, height; } TextBox;
typedef struct { uint8_t variant; int8_t exits[4]; } RoomLink;
typedef struct { int8_t dx,dy; } WalkingStep;
/* 1D36D/1D48A. Text word: bit 15 highlighted, bit 14 disabled, low 14
   bits the COMMAND id. The handler is a CS offset (1D454 jumps to it). */
typedef struct { uint16_t text, handler; } MenuEntry;
enum { MENU_HIGHLIGHT=0x8000, MENU_DISABLED=0x4000, MENU_TEXT=0x3fff };
/* 1D338. Byte 0 is the level compared by set_command_menu, byte 1 the
   offset of the visible page (negative when 1D397 shows More). */
typedef struct { uint8_t level; int8_t page; } MenuHeader;
/* 21BE. One entry per open menu: the table and its close handler. */
typedef struct { uint16_t table, close; } MenuStackEntry;
/* 1D815. Seven near handlers selected by [2570]: the right button uses
   the word after the left one, so press[1] is [si+4] and so on. */
typedef struct {
    uint16_t move;
    uint16_t press[2];
    uint16_t release[2];
    uint16_t drag[2];
} InputHandlers;
typedef struct { uint16_t sprite, x, y; } SpritePlacement;
typedef struct { SpritePlacement pose; uint16_t end; } CourtPose;
typedef struct { uint16_t x, y; } ActorAnchor;
typedef struct { uint16_t left, top, right, bottom; } PanelBounds;
typedef struct { PanelBounds bounds; uint16_t flags, sprite, handler; } PanelControl;
typedef struct { uint16_t flags, sprite; } PanelState;
typedef struct { uint16_t text,x,y; uint8_t ink,paper; } TextPlacement;
typedef struct { PanelControl background, arrows[4], centre; } DirectionPanel;
typedef struct { uint8_t level, enabled; uint16_t x,y,gain_handler; } MixerControl;

typedef struct {
    uint16_t combat_cycle;
    uint16_t ticks;
    /* The travel code uses this same saved word as longitude. */
    union {
        struct { uint8_t room, type; };
        uint16_t longitude;
    };
    uint8_t mode;
    uint8_t site;
    uint8_t current_type;
    uint8_t current_site;
    uint8_t story_flags;
    uint8_t last_room;
    uint8_t next_room;
    uint8_t previous_room;
    uint16_t met;
    uint16_t followers;
    uint16_t present;
    uint16_t contacted;
    uint16_t actor_elapsed_time;
    uint8_t selected_actor_flags;
    uint8_t dialogue_status;
    uint8_t offer_index;
    uint8_t command_count;
    uint8_t merchant_flags;
    uint8_t merchant_patience;
    uint8_t days_since_trade;
    uint8_t debt_age;
    uint16_t smuggler_debt;
    uint8_t indebted_merchants;
    uint8_t event;
    uint8_t transmission_type;
    uint8_t visits;
    uint8_t discovery;
    uint8_t discovered_sietches;
    uint8_t troops_recruited;
    uint8_t charisma;
    uint8_t stage;
    uint8_t battle;
    uint16_t troop_site;
    uint8_t troop_id;
    uint8_t troop_job;
    uint8_t troop_order;
    uint8_t troop_region;
    uint16_t troop_status_flags;
    uint16_t troop_skill_flags;
    uint8_t effective_morale;
    uint8_t selected_skill;
    uint8_t troop_skills[3];
    uint8_t troop_equipment;
    uint8_t troop_size;
    uint8_t gear_added;
    uint8_t gear_removed;
    uint8_t ornithopter_assigned;
    uint8_t days_since_contact;
    uint8_t assignment_days;
    uint16_t assignment_ticks;
    uint16_t current_production;
    uint16_t accumulated_work;
    uint16_t estimated_yield;
    uint16_t mean_yield;
    uint8_t out_of_range;
    uint8_t site_type;
    uint8_t site_suffix;
    uint8_t site_name;
    uint8_t site_risk;
    uint8_t site_flags;
    uint8_t site_spice;
    uint8_t available_equipment;
    uint8_t site_water;
    uint8_t equipment_counts[7];
    uint16_t allied_status_flags;
    uint16_t allied_skill_flags;
    uint8_t stationed_allies;
    uint8_t stationed_enemies;
    uint8_t stationed_tasks[15];
    uint8_t stationed_regions[13];
    uint8_t incoming_allies;
    uint8_t incoming_enemies;
    uint8_t incoming_tasks[16];
    uint8_t independent_troops;
    uint8_t allied_count;
    uint8_t hostile_count;
    uint8_t reserved_0093[1];
    uint16_t hostile_strength;
    uint16_t allied_strength;
    uint16_t hostile_losses, allied_losses;
    uint8_t force_ratio;
    uint8_t trade_price;
    uint8_t merchant_mood;
    uint8_t reply;
    uint16_t spice_stockpile;
    uint16_t allied_territory;
    uint16_t enemy_territory;
    uint16_t daily_production;
    uint16_t estimated_enemy_production;
    uint16_t allied_population;
    uint16_t enemy_population;
    uint16_t previous_production;
    uint16_t production_increase;
    uint16_t production_decrease;
    uint16_t shipping_options[4];
    uint16_t emperor_demand;
    uint8_t payment_reputation;
    uint8_t shipment_flags;
    uint16_t selected_shipment;
    uint8_t final_assault_stage;
    uint8_t demand_count;
    uint8_t enemy_attack_count;
    uint8_t actor_slot_rotation;
    uint8_t book_enabled;
    uint8_t reserved_00c7[1];
    uint8_t transmission_count;
    uint8_t unread_transmissions;
    NearestSite nearest_site;
    uint8_t days_late;
    NearestSite nearest_known_site;
    uint8_t reminder_counter;
    NearestSite nearest_hidden_site;
    uint8_t read_transmission;
    NearestSite nearest_known_fort;
    uint8_t travel_direction;
    NearestSite nearest_hidden_fort;
    uint8_t desert_rescue;
    uint8_t panel_frame;
    uint8_t message_actor;
    uint8_t contact_mode;
    uint8_t previous_unread_count;
    uint8_t nursery_progress;
    uint8_t captain_morale;
    uint16_t captain_progress;
    uint8_t reserved_00f0[2];
    uint8_t prison_name;
    uint8_t prison_region;
    uint8_t desert_exposure;
    uint8_t desert_warning, harvester_visible;
    uint8_t site_actor_mask;
    uint8_t plague_count;
    uint8_t healing_clock;
    uint8_t ecology_active;
    uint8_t current_view;
    uint8_t reserved_00fc[1];
    uint8_t battle_balance;
    uint8_t previous_stage;
    uint8_t stage_days;
    Site sites[70];
    uint16_t site_end;
    Troop troops[67];
    uint8_t troop_end;
    Site retired_troop_site;
    Actor actors[16];
    Merchant merchants[6];
    uint8_t reserved_113e[1];
    uint16_t last_merchant;
    uint8_t goods_count;
    uint8_t harvester_risk[12];
    uint16_t location;
    uint16_t last_site;
    uint8_t companions[2];
    uint16_t stage_44_time;
    uint16_t plague_day;
    uint16_t pending_shipment;
    uint16_t liberation_mask;
    uint16_t results_day_reference;
    uint16_t results_values[6];
    uint8_t results_trends[6];
    uint16_t previous_stockpile;
    uint16_t spice_spent_today;
    uint16_t last_time_update;
    uint16_t telepathy_range;
    uint8_t recruitment_threshold;
    uint8_t transmissions[20];
    uint16_t spice_deadline;
    uint8_t location_message_flag;
    uint8_t location_message_count;
    uint8_t location_messages[40];
    uint8_t reserved_11b9[2];
    uint8_t successful_shipments;
    uint8_t recent_combat;
    uint16_t history_end;
    uint16_t history_cursor;
    uint16_t overview_x;
    uint16_t overview_y;
    uint16_t travel_destination;
    uint8_t bearing;
    uint8_t manual_heading;
    uint8_t flight;
    uint8_t flight_panel_lock;
    uint8_t exploration;
    uint16_t latitude_fraction;
    uint16_t summary_site;
    uint8_t map_popup_height[3];
    uint16_t prospector_route[3];
    uint8_t reserved_11d9[2];
    uint16_t infected_site;
    uint8_t battle_sprites[12];
    uint8_t reserved_11e9[2];
    uint16_t credits_phrase;
    uint16_t place_name_id;
    uint16_t place_suffix_id;
    uint16_t item_text_id;
    uint16_t job_text_id;
    uint16_t occupation_age_text_id;
    uint16_t skill_text_ids[3];
    uint16_t direction_text_id;
    uint16_t region_name_id;
    uint16_t player_name_id, equipment_name_id;
    uint16_t reserved_1205[3];
    SpritePlacement palace_overlays[4];
    uint16_t overlay_end;
    RoomLink palace_rooms[12];
} World;

typedef struct {
    uint16_t phrase, command, x, y;
    uint8_t ink, paper;
} PortraitGesture;

/* 14E46..14E6E. The side positions keep their original heights. */
typedef struct {
    int16_t left, left_y, right, right_y, center;
    uint16_t sprite;
} ExteriorLandmark;

_Static_assert(sizeof(ExteriorLandmark)==12 && offsetof(ExteriorLandmark,left)==0 &&
               offsetof(ExteriorLandmark,right)==4 && offsetof(ExteriorLandmark,center)==8 &&
               offsetof(ExteriorLandmark,sprite)==10, "DS:1960 exterior landmark");

/* The interface state DOS keeps among its tables (DS:14C8..3811) and
   changes as the game runs: the panels and menus it edits in place and a
   few settings. ui_image (startup.c) has the startup values; the tables it
   never writes are in tables.h. None of it is part of a save. Each
   comment gives the DS address. */
typedef struct {
    SpritePlacement console_panels[3]; /* 14C8: 127C9 and 1274E step the lamps */
    PanelBounds site_popup;   /* 1668: 15EE4 places the open site popup */
    uint8_t selected_troop;   /* 1954 */
    uint8_t summary_troop;    /* 1955 */
    ExteriorLandmark landmark; /* 1960 */
    uint16_t globe_longitude; /* 197C */
    int16_t globe_latitude;   /* 197E */
    uint16_t overview_longitude; /* 1980: inset centre, 1541F copies 197C */
    int16_t overview_latitude;   /* 1982 */
    /* 1AE6. 1D6B7 scans the 24 items from hud_items to book_clip_item. */
    union {
        PanelControl panel_items[24]; /* stride 0Eh */
        struct {
            PanelControl hud_items[7];
            PanelControl command_rows[5];
            DirectionPanel active_panel;
            PanelControl caption, portrait, viewport;
            PanelControl companion_slots[2];
            PanelControl book_clip_item; /* 1C28; flags 1C30, handler B1EE */
        };
    };
    DirectionPanel room_panel;    /* 1C76 */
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
    /* 21F8..2207, the flight commands 12FD7 copies into 1F0E. */
    MenuEntry change_destination; /* 21F8: 58h, 1497A */
    MenuEntry skip_destination;   /* 21FC: A9h, 14FFB */
    MenuEntry back_to_start;      /* 2200: ACh, 150A5 */
    MenuEntry nearest_place;      /* 2204: AAh, 150C4 */
    uint16_t scene_table;         /* 2220: 1FAE or 1FBA, for 12EBF */
    uint8_t companion_timer[2];   /* 2222 */
    /* 2224, 222C, 2234: three balloon rectangles; 191CE stores the
       sheet's 22A8 margin in each left edge. */
    uint16_t balloon_layouts[12];
    uint8_t opening;              /* 227D */
    uint16_t portrait_id;         /* 22A6 */
    uint8_t sky_fade_mode;        /* 22E3 */
    uint16_t book_page;           /* 2406 */
    uint16_t book_clip;           /* 243E */
    int16_t globe_tilt;           /* 2460: the centre row, 1BA96 */
    uint16_t input_handlers;      /* 2570: DS offset of the active record */
    uint8_t time_paused;          /* 2788 */
    uint16_t cue_ticks, cue_fraction; /* 2882h, 2884h: 1A87E, per 1A7C2 cue */
    MixerControl volume[3];       /* 288E: 1A502 draws, 1A5DF drags */
    MixerControl pan[3];          /* 28A6: 1A49C draws */
    uint8_t mixer_control;
    uint8_t captions;
    uint8_t saved_captions;
    uint8_t audio_flags;
    uint8_t playlist[10];
    uint8_t music_mode;
} Interface;

typedef struct {
    uint8_t sky;
    uint8_t sky_delay;
    union {
        uint8_t ecology_changed;
        uint8_t skip_panel_close; /* 46D8: 17B0F, 17B2B, 17B36 */
    };
    uint8_t defeat;
    uint8_t fast_forward;
    uint16_t phase_remaining;
    uint8_t phase_pending;
    uint8_t day_change;
    uint8_t animate_sky;
    uint8_t room_state;
    uint16_t spice_remainder;
    uint8_t reserved_46e3[8];
    uint8_t display_flags;
    uint8_t map_changes;
    /* 46ED. Near handler that redraws the active map: 4377 navigation
       (14346), 49A0 flight (1499A) or the value 15A8F stores. */
    uint16_t map_redraw;
    uint16_t contact_troop;
    uint16_t moving_troop;
    uint8_t local_orders;
    uint8_t report_ready; /* 17C3B, cleared by 17B58 */
    /* 46F5. The inventory of the selected chief is open: 17CBB sets it,
       17D68 clears it; 15C76 sends a click to 17E97/17EB8 while set. */
    uint8_t inventory_open;
    uint8_t marker_phase, popup_kind;
    uint16_t popup_site;
    /* 46FA: the troop record of the open summary, which 178D0 stores
       and 179DE clears. */
    uint16_t summary_record;
    uint8_t reserved_46fc[2];
    uint8_t available_equipment[7];
    /* 4705: the chief's gear, one byte per item, unpacked by 17EFB. */
    uint8_t assigned_gear[7];
    uint16_t best_distance;
    uint16_t best_site;
    /* 4710. The region inset: 11C1/11C3 copied at 1540A or set by 179EE,
       the far edges set by 1542F. */
    PanelBounds overview_rectangle;
    uint16_t route[3];
    uint8_t reserved_471e[2];
    /* 4720. The rectangle the inset grows from: 1E6E (15400) or 18F3
       (18129); 1553E exchanges it with 0. */
    uint16_t overview_zoom_from;
    uint8_t overview_flag; /* 4722: FF for the second legend (15970) */
    uint8_t overview_drag; /* 4723: 1597D starts moving the inset, 159A1 ends it */
    int8_t spice_level;    /* 4724: the outlined scale step or FF, 15630 and 15774 */
    uint8_t legend_colour; /* 4725: FE plain or F5 selected, 15647 and 157B7 */
    uint8_t danger_timer;
    uint8_t flight_updates; /* 4727, enabled at 14779 and cleared at 14FCB */
    uint8_t flight_map;
    uint16_t last_flight_step;
    uint16_t flight_progress;
    uint16_t aircraft_x;
    uint16_t aircraft_y;
    uint8_t aircraft_pose, aircraft_animation;
    uint8_t working_harvesters;
    uint8_t total_harvesters;
    uint8_t journey_count;
    uint8_t trail_pattern;
    uint8_t morale_bonus;
    uint8_t route_count;
    uint8_t trail_color;
    uint8_t combat_active;
    uint8_t combat_flags;
    uint16_t gurney_site;
    /* 473E. The destination picker draws the cockpit (1) rather than
       the worm's desert (0). Set by 136A3, 142B0, 142F5 and 150E1. */
    uint8_t cockpit_picker;
    uint8_t reserved_473f[23];
    uint16_t fremen;
    uint16_t chiefs[8];
    uint16_t captain;
    uint8_t chief_count;
    uint8_t prospector_slot;
    uint8_t chief_slot;
    uint8_t choice;
    /* 476E/4772 the portrait idle timer 1C85B starts (CE7A, 1770h);
       4770 the CE7A 11AF9 last polled it at. */
    uint16_t idle_start, idle_poll, idle_period;
    uint8_t scripted_scene;
    uint8_t scene_blink;
    uint8_t saved_room;
    uint8_t saved_room_state;
    uint16_t cast_list;
    uint16_t scene;
    uint16_t current_line;
    uint8_t reserved_477e[2];
    uint16_t phrase;
    uint16_t caption_top;    /* 4782: 1903D, 1908F */
    uint16_t margin_left, margin_right, margin_top, margin_bottom;
    uint8_t phrase_words;    /* 478C: 18E16 clears it, 18E9E adds each line's words */
    uint16_t phrase_height, phrase_width;
    uint16_t phrase_x, phrase_y, phrase_origin_x, phrase_origin_y;
    uint8_t phrase_layout;
    uint16_t phrase_spacing;
    uint8_t reserved_479c[2];
    uint16_t phrase_shown;   /* 479E: 1889C sets it, 197CF and 198E6 clear it */
    uint8_t reserved_47a0[2];
    uint16_t actor_offset;
    uint8_t room_flags;
    uint8_t response;
    uint8_t skip_reactions;  /* 47A6: FFh from 12DBA, 135AD clears it and returns */
    uint8_t reaction;
    uint8_t end_dialogue;
    uint8_t interruption;
    uint16_t first_room_actor;  /* 47AA, 130C6 stores SI and 198E6 clears it */
    uint8_t reserved_47ac[10];
    uint16_t phrase_next; /* 47B6, next section in A840 or zero */
    uint8_t reserved_47b8[2];
    uint16_t next_line;
    uint16_t phrase_cursor; /* 47BC */
    uint16_t dialogue_group;
    uint8_t reserved_47c0[2];
    uint8_t skip_mask;
    uint8_t mirror_portraits;  /* 47C3: 10F35 has paired Chani with Paul */
    uint16_t speaker;
    uint8_t reserved_47c6[2];
    uint16_t portrait_frame;  /* 47C8, displayed frame or zero */
    uint8_t reserved_47ca[18];
    uint8_t shared_voice, replay_shared_voice; /* 47DC, 47DD */
    uint16_t line_flags;
    uint8_t phrase_mode; /* 188B6 */
    uint16_t action;
    uint8_t reserved_47e3;
    uint16_t action_detail;
    uint16_t place;
    uint8_t reserved_47e8[16];
    ActorAnchor anchors[23];
    uint8_t reserved_4854[9];
    uint8_t battle_effect;
} Session;

/* DS:485E follows Session, which keeps its 0x188-byte record. */
typedef struct {
    uint8_t reserved_485e[32];
    /* 487E. The first terrain film of a flight: 1 DFL2 on the worm,
       2 MNT1 in the ornithopter. 137FF starts it, 14EC7 returns to it. */
    uint16_t flight_film;
} SessionTail;

/* DS:DC00. Read-ahead consumes the queued film at 1CB7C. */
typedef struct {
    uint16_t current, next;
} FlightFilms;

_Static_assert(sizeof(FlightFilms)==4 && offsetof(FlightFilms,next)==0xdc02-0xdc00,
               "CD terrain movie selection");

/* DS:DC66. The list 1D9D2 dispatch_timed_callbacks walks on every pass
   of 1D815. 1DA25 appends, 1DA5F removes by handler, 1DA53 clears. */
typedef struct {
    uint16_t period;  /* 0 fires on every pass */
    uint16_t elapsed; /* ticks since the last call, modulo period */
    uint16_t handler; /* CS offset of the callback */
} TimedCallback;

typedef struct {
    uint16_t frame;     /* DC66: nonzero while 1D9D2 is inside a callback */
    uint16_t last_tick; /* DC68: CE7A at the previous dispatch */
    uint16_t count;     /* DC6A */
    TimedCallback entries[20]; /* DC6C */
} TimedCallbacks;

#pragma pack(pop)

_Static_assert(sizeof(TimedCallback)==6 &&
               offsetof(TimedCallbacks,last_tick)==0xdc68-0xdc66 &&
               offsetof(TimedCallbacks,count)==0xdc6a-0xdc66 &&
               offsetof(TimedCallbacks,entries)==0xdc6c-0xdc66 &&
               sizeof(TimedCallbacks)==0xdce4-0xdc66, "CD timed callback list");

_Static_assert(sizeof(CursorShape)==68 && sizeof(ClockIcon)==4, "DS records");
_Static_assert(sizeof(Site)==28 && sizeof(Troop)==27 && sizeof(Actor)==16, "CD record sizes");
_Static_assert(offsetof(World,sites)==0x100 && offsetof(World,troops)==0x8aa &&
               offsetof(World,actors)==0xfd8 && sizeof(World)==0x1261, "CD save layout");
_Static_assert(sizeof(Session)==0x188, "Session record layout");
_Static_assert(offsetof(Session,report_ready)==0x46f4-0x46d6 &&
               offsetof(Session,marker_phase)==0x46f6-0x46d6 &&
               offsetof(Session,popup_kind)==0x46f7-0x46d6 &&
               offsetof(Session,popup_site)==0x46f8-0x46d6,"CD map panel state");
_Static_assert(offsetof(Session,phrase_layout)==0x4799-0x46d6 &&
               offsetof(Session,phrase_spacing)==0x479a-0x46d6 &&
               offsetof(Session,phrase_mode)==0x47e0-0x46d6,"CD phrase layout");
_Static_assert(offsetof(Session,skip_panel_close)==0x46d8-0x46d6,"CD panel transition flag");
_Static_assert(offsetof(Session,map_redraw)==0x46ed-0x46d6 &&
               offsetof(Session,contact_troop)==0x46ef-0x46d6, "CD map redraw handler");
_Static_assert(offsetof(Session,cockpit_picker)==0x473e-0x46d6, "CD picker style");
_Static_assert(offsetof(Session,shared_voice)==0x47dc-0x46d6 &&
               offsetof(Session,replay_shared_voice)==0x47dd-0x46d6 &&
               offsetof(Session,phrase_cursor)==0x47bc-0x46d6, "dialogue cursor and voice");
_Static_assert(offsetof(Session,first_room_actor)==0x47aa-0x46d6 &&
               offsetof(Session,portrait_frame)==0x47c8-0x46d6, "CD portrait frames");
_Static_assert(offsetof(Session,mirror_portraits)==0x47c3-0x46d6, "CD mirror portraits");
_Static_assert(offsetof(Session,inventory_open)==0x46f5-0x46d6 &&
               offsetof(Session,available_equipment)==0x46fe-0x46d6, "CD inventory flag");
/* 18F28 prepare_phrase_background. */
_Static_assert(offsetof(Session,margin_left)==0x4784-0x46d6 &&
               offsetof(Session,margin_bottom)==0x478a-0x46d6 &&
               offsetof(Session,phrase_height)==0x478d-0x46d6 &&
               offsetof(Session,phrase_width)==0x478f-0x46d6 &&
               offsetof(Session,phrase_x)==0x4791-0x46d6 &&
               offsetof(Session,phrase_y)==0x4793-0x46d6 &&
               offsetof(Session,phrase_origin_x)==0x4795-0x46d6 &&
               offsetof(Session,phrase_origin_y)==0x4797-0x46d6, "CD phrase background");
/* 1D50F update_command_hover and its pickers 19285/192C9. */
_Static_assert(offsetof(World,companions)==0x1152 && offsetof(World,flight)==0x11c9 &&
               offsetof(Session,flight_updates)==0x4727-0x46d6 &&
               offsetof(Session,last_flight_step)==0x4729-0x46d6 &&
               offsetof(Session,aircraft_x)==0x472d-0x46d6 &&
               offsetof(Session,aircraft_y)==0x472f-0x46d6 &&
               offsetof(Session,aircraft_pose)==0x4731-0x46d6 &&
               offsetof(Session,aircraft_animation)==0x4732-0x46d6 &&
               offsetof(Session,prospector_slot)==0x476b-0x46d6 &&
               offsetof(Session,idle_start)==0x476e-0x46d6 &&
               offsetof(Session,idle_poll)==0x4770-0x46d6 &&
               offsetof(Session,idle_period)==0x4772-0x46d6 &&
               offsetof(Session,scripted_scene)==0x4774-0x46d6 &&
               offsetof(Session,scene_blink)==0x4775-0x46d6 &&
               offsetof(Session,phrase_next)==0x47b6-0x46d6 &&
               offsetof(Session,speaker)==0x47c4-0x46d6 &&
               offsetof(Session,phrase_shown)==0x479e-0x46d6 &&
               offsetof(Session,anchors)==0x47f8-0x46d6, "CD command hover");
_Static_assert(0x46d6+sizeof(Session)==0x485e &&
               offsetof(SessionTail,flight_film)==0x487e-0x485e, "CD flight film");

typedef struct {
    uint32_t ticks;
    uint16_t message_time; /* DC5A: last input or location entry, read by 12B5A */
    TimedCallbacks callbacks; /* DC66 */
    uint16_t target, origin;
    uint8_t paused, language, blocked, globe;
    uint8_t companion_phase;
    /* DC34 current buttons in the low byte, the previous sample in the
       high byte (1DB4C). Bit 0 left, bit 1 right. */
    uint16_t buttons;
    int16_t pointer_x, pointer_y;           /* DC36/DC38 */
    int16_t last_pointer_x, last_pointer_y; /* DC62/DC64 */
    uint16_t repeat_item;  /* DC5C: DS offset of the 4000h item held, 0 none */
    uint16_t repeat_time;  /* DC5E: tick of the last fire */
    uint16_t pressed_item; /* DC60: DS offset of the item drawn pressed */
    int8_t menu_page;      /* DCE4 */
    uint8_t more_row;      /* DCE5 */
    uint8_t menu_transition; /* DCE6 */
    uint8_t hover_row;     /* DCE7 */
    uint8_t menu_rows;     /* DCE8 */
    uint8_t enter_key;     /* CE9D: scan code 1Ch held (1DF1E) */
    uint8_t ctrl_key;      /* CE9E: FFh with scan code 1Dh held */
    uint8_t scan_code;     /* CEE8: the last make code IRQ 1 took */
    uint8_t escape_key;    /* CEE9: last 1DE54 result */
    uint8_t space_key;     /* CEBA: scan code 39h held */
    uint8_t keypad_enter;  /* CEE6: E0h 1Ch held */
    uint8_t fire_keys;     /* DC57: the keys 1DF79 last added to DC34 */
    uint8_t pause_key;     /* CE9A: scan code 19h (P) held */
    uint8_t pause_enabled; /* CE80: 1DE7B pauses only while it is set */
    uint8_t keypad[13];    /* CEC8: scan codes 47h..53h held */
    /* CEDB..CEE7, which 1DF67 ORs in at [SI+12h] after the LODSB: the
       scan codes 5Ah..66h, which IRQ 1 (below 5Ah only) never sets. */
    uint8_t keypad_high[13];
    PointerMotion motion;  /* DC50..DC56: 1E1D1's Ctrl motion */
    /* Port: 1DEAC has drawn the pause notice on the visible page and
       1DF07 has not restored the panel yet. */
    uint8_t pause_notice;
    /* DC46: the cursor is drawn while not negative. 1DBB2 hide_cursor
       counts down, 1DBEC show_cursor up, 1DC20 update_cursor sets 0. */
    int16_t cursor_x, cursor_y; /* DC42/DC44: last drawn hotspot */
    int8_t cursor_visible;
    uint16_t cursor_offset; /* 2582: DS address of the selected mask pair */
    uint8_t globe_results; /* DD02: FFh with the results over the globe */
    Cursor glide; /* DC4A..DC4F */
    FlightFilms films; /* DC00, DC02 */
} Runtime;

extern Runtime runtime;
extern World world;
extern Interface ui;
extern Session session;
extern SessionTail session_tail;
extern uint8_t script_data[0x11f8];

/* The original tables and script operands contain 16-bit record addresses. */
static inline unsigned site_offset(const Site *s)
{
    if (s==&world.retired_troop_site) return 0xfbc;
    return 0x100+28u*(unsigned)(s-world.sites);
}

static inline unsigned troop_offset(const Troop *t)
{
    return 0x8aa+27u*(unsigned)(t-world.troops);
}

static inline Site *site_at(unsigned p)
{
    if (p==0xfbc) return &world.retired_troop_site;
    if (p<0x100 || p>=0x8a8 || (p-0x100)%sizeof(Site)) return NULL;
    return &world.sites[(p-0x100)/sizeof(Site)];
}

static inline Troop *troop_at(unsigned p)
{
    if (p<0x8aa || p>=0xfbb || (p-0x8aa)%sizeof(Troop)) return NULL;
    return &world.troops[(p-0x8aa)/sizeof(Troop)];
}

const RoomLink *room_link(unsigned type, unsigned room);
const char *resource_name(unsigned id);
const char *movie_name(unsigned id);
unsigned movie_ticks(unsigned id);
/* The constant tables, after the types they use. */
#include "tables.h"

#endif
