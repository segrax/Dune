#include "joystick.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "joystick:%d %s\n", __LINE__, #expr); return 1; } } while (0)

static int trace(void)
{
    Joystick stick;
    uint16_t cx, cy, x, y;
    unsigned buttons;
    char line[160];
    while (fgets(line, sizeof line, stdin)) {
        CHECK(sscanf(line, "%hu%hu%hu%hu%hu%hu%hu%hu%u", &stick.left, &stick.right,
                     &stick.up, &stick.down, &cx, &cy, &x, &y, &buttons) == 9);
        calibrate_joystick(&stick, cx, cy);
        JoystickInput keys = poll_joystick(&stick, x, y, buttons);
        printf("%u %u %u %u %u %u %u %u %u\n", stick.left, stick.right, stick.up, stick.down,
               keys.left, keys.right, keys.up, keys.down, keys.fire);
    }
    return ferror(stdin) != 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--trace"))
        return trace();
    Joystick stick = {0};
    CHECK(!calibrate_joystick(&stick, 3, 512));
    CHECK(!calibrate_joystick(&stick, 512, 1028));
    CHECK(calibrate_joystick(&stick, 4, 1027));
    CHECK(calibrate_joystick(&stick, 100, 100));
    CHECK(stick.left == 2 && stick.right == 6 && stick.up == 513 && stick.down == 1540);
    JoystickInput keys = poll_joystick(&stick, 3, 1539, 0xcf);
    CHECK(!keys.left && !keys.right && !keys.up && !keys.down && !keys.fire);
    keys = poll_joystick(&stick, 2, 1540, 0x10);
    CHECK(keys.left == 255 && !keys.right && !keys.up && keys.down == 255 && keys.fire == 255);
    keys = poll_joystick(&stick, 6, 513, 0x20);
    CHECK(!keys.left && keys.right == 255 && keys.up == 255 && !keys.down && keys.fire == 255);
    return 0;
}
