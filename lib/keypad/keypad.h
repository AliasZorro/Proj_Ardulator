#ifndef KEYPAD_H
#define KEYPAD_H

/**
 * 4x4 matrix keypad on an Arduino Uno (ATmega328P), no Arduino core needed.
 *
 *   ROW1..ROW4 -> D9, D8, D7, D6   (outputs)
 *   COL1..COL4 -> D5, D4, D3, D2   (inputs with internal pull-ups)
 */

/** Configures the keypad pins. Call once at start-up. */
void keypad_init(void);

/**
 * @brief Non-blocking key read with debounce.
 * @return The key character once per key press, or 0 if nothing new was pressed.
 */
char keypad_get_key(void);

#endif /* KEYPAD_H */
