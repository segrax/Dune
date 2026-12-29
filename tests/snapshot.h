#include "state.h"
#include <string.h>

static World saved_world;
static Interface saved_ui;
static Session saved_session;
static Runtime saved_runtime;
static uint8_t saved_script[sizeof script_data];

static void snapshot_take(void)
{
    saved_world = world;
    saved_ui = ui;
    saved_session = session;
    memcpy(&saved_runtime, &runtime, sizeof runtime);
    memcpy(saved_script, script_data, sizeof script_data);
}

static int snapshot_changed(void)
{
    return memcmp(&world, &saved_world, sizeof world) ||
           memcmp(&ui, &saved_ui, sizeof ui) ||
           memcmp(&session, &saved_session, sizeof session) ||
           memcmp(&runtime, &saved_runtime, sizeof runtime) ||
           memcmp(script_data, saved_script, sizeof script_data);
}
