#include "joystick.h"

/* 1EA32. Keep even a partially configured set of thresholds at 39ABh. */
int calibrate_joystick(Joystick *stick, uint16_t x, uint16_t y)
{
    if (stick->left || stick->right || stick->up || stick->down)
        return 1;
    if (x < 4 || x > 1027 || y < 4 || y > 1027)
        return 0;
    stick->left = x / 2;
    stick->right = x + stick->left;
    stick->up = y / 2;
    stick->down = y + stick->up;
    return 1;
}

/* 1DD10. Equality activates the direction. The lower limit is tested
   first, which also defines the result for overlapping thresholds. */
JoystickInput poll_joystick(const Joystick *stick, uint16_t x, uint16_t y, unsigned buttons)
{
    JoystickInput keys = {0};
    if (x <= stick->left)
        keys.left = 0xff;
    else if (x >= stick->right)
        keys.right = 0xff;
    if (y <= stick->up)
        keys.up = 0xff;
    else if (y >= stick->down)
        keys.down = 0xff;
    if (buttons & 0x30)
        keys.fire = 0xff;
    return keys;
}
