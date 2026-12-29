/* Phase lockstep for check_sim.py. Each record holds the state before and
   after time_advance, which check_sim.py replays through DOS 10FD9. */
#include "sim_state.h"

int main(void)
{
    if (!sim_begin()) return 1;
    for (unsigned e = 0; e < EPISODES; ++e) {
        if (!sim_episode(e)) return 1;
        for (unsigned p = 0; p < PHASES; ++p) {
            unsigned phases = rnd(8) ? 1 : 1 + rnd(3);
            world.combat_cycle = (uint16_t)rnd(65536);
            /* A phase the clock already counted runs first at 10FF3. */
            session.phase_pending = (uint8_t)(rnd(6) == 0);
            putchar((int)phases);
            block();
            time_advance(phases);
            block();
        }
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}
