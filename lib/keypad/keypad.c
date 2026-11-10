#include "keypad.h"

#include <avr/io.h>
#include <stdint.h>

#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#include <util/delay.h>

#define ROWS 4
#define COLS 4

static const char keymap[ROWS][COLS] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}
};

/* Rows: ROW1=D9=PB1, ROW2=D8=PB0, ROW3=D7=PD7, ROW4=D6=PD6 */
#define ROW_MASK_B ((1 << PB1) | (1 << PB0))
#define ROW_MASK_D ((1 << PD7) | (1 << PD6))

/* Columns: COL1=D5=PD5, COL2=D4=PD4, COL3=D3=PD3, COL4=D2=PD2 */
static const uint8_t colBits[COLS] = {PD5, PD4, PD3, PD2};
#define COL_MASK_D ((1 << PD5) | (1 << PD4) | (1 << PD3) | (1 << PD2))

static void rows_release(void) {
    PORTB |= ROW_MASK_B;
    PORTD |= ROW_MASK_D;
}

static void row_select(uint8_t r) {
    rows_release();
    switch (r) {
        case 0: PORTB &= (uint8_t)~(1 << PB1); break;
        case 1: PORTB &= (uint8_t)~(1 << PB0); break;
        case 2: PORTD &= (uint8_t)~(1 << PD7); break;
        case 3: PORTD &= (uint8_t)~(1 << PD6); break;
    }
}

/* Raw scan: returns the key currently held down, or 0 */
static char scan(void) {
    for (uint8_t r = 0; r < ROWS; r++) {
        row_select(r);
        _delay_us(5);                       /* let the lines settle */
        uint8_t in = PIND;
        for (uint8_t c = 0; c < COLS; c++) {
            if (!(in & (1 << colBits[c]))) {    /* pulled low = pressed */
                rows_release();
                return keymap[r][c];
            }
        }
    }
    rows_release();
    return 0;
}

void keypad_init(void) {
    DDRB |= ROW_MASK_B;                     /* rows = outputs, idle high */
    DDRD |= ROW_MASK_D;
    DDRD &= (uint8_t)~COL_MASK_D;           /* columns = inputs */
    PORTD |= COL_MASK_D;                    /* with pull-ups */
    rows_release();
}

char keypad_get_key(void) {
    static char last = 0;

    char k = scan();
    if (k == 0) { last = 0; return 0; }     /* released */
    if (k == last) return 0;                /* still held: report only once */

    _delay_ms(20);                          /* debounce */
    if (scan() != k) return 0;

    last = k;
    return k;
}
