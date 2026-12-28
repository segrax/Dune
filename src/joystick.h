#ifndef DUNE_JOYSTICK_H
#define DUNE_JOYSTICK_H

#include <stdint.h>

/* Game port discharge counts. A zeroed block requests initial calibration. */
typedef struct {
    uint16_t left, right, up, down;
} Joystick;

/* Same byte levels as the keypad scan table. */
typedef struct {
    uint8_t left, right, up, down, fire;
} JoystickInput;

int calibrate_joystick(Joystick *stick, uint16_t x, uint16_t y);
/* Buttons are active high after the game port read, in bits 4 and 5. */
JoystickInput poll_joystick(const Joystick *stick, uint16_t x, uint16_t y, unsigned buttons);

#endif
