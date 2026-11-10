#include "lcd_i2c.h"

#include <avr/io.h>

#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#include <util/delay.h>

#define TWI_FREQ 100000UL

/* PCF8574 pin mapping used by the common LCD backpacks */
#define PIN_RS 0x01
#define PIN_RW 0x02
#define PIN_EN 0x04
#define PIN_BL 0x08

static bool backlightOn = true;

/* ---------- Minimal polling I2C master ---------- */
static void twi_init(void) {
    PORTC |= (1 << PC4) | (1 << PC5);                 /* internal pull-ups on SDA/SCL (like Arduino's Wire) */
    TWSR = 0;                                         /* prescaler = 1 */
    TWBR = (uint8_t)(((F_CPU / TWI_FREQ) - 16) / 2);
}

static void twi_start(void) {
    TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT))) {}
}

static void twi_write(uint8_t data) {
    TWDR = data;
    TWCR = (1 << TWINT) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT))) {}
}

static void twi_stop(void) {
    TWCR = (1 << TWINT) | (1 << TWEN) | (1 << TWSTO);
    while (TWCR & (1 << TWSTO)) {}                    /* wait until STOP has really been sent */
}

static void expander_write(uint8_t data) {
    twi_start();
    twi_write((uint8_t)(LCD_I2C_ADDR << 1));          /* address + write bit */
    twi_write(data);
    twi_stop();
}

/* ---------- HD44780 in 4-bit mode ---------- */
static void write4(uint8_t nibble, uint8_t rs) {
    uint8_t data = (uint8_t)((nibble << 4) | (backlightOn ? PIN_BL : 0) | (rs ? PIN_RS : 0));
    expander_write(data | PIN_EN);                    /* EN high */
    _delay_us(1);
    expander_write(data);                             /* EN low: latches the nibble */
    _delay_us(50);
}

static void send(uint8_t byte, uint8_t rs) {
    write4(byte >> 4, rs);
    write4(byte & 0x0F, rs);
}

void lcd_init(void) {
    twi_init();
    _delay_ms(50);                                    /* LCD power-up time */
    expander_write(backlightOn ? PIN_BL : 0);

    /* Sequence that forces 4-bit mode */
    write4(0x03, 0); _delay_ms(5);
    write4(0x03, 0); _delay_us(150);
    write4(0x03, 0);
    write4(0x02, 0);

    send(0x28, 0);        /* 4-bit, 2 lines, 5x8 font */
    send(0x0C, 0);        /* display on, cursor off */
    send(0x06, 0);        /* cursor moves right */
    lcd_clear();
}

void lcd_clear(void) {
    send(0x01, 0);
    _delay_ms(2);
}

void lcd_set_cursor(uint8_t col, uint8_t row) {
    static const uint8_t rowOffset[2] = {0x00, 0x40};
    if (row > 1) row = 1;
    send((uint8_t)(0x80 | (rowOffset[row] + col)), 0);
}

void lcd_putc(char c) {
    send((uint8_t)c, 1);
}

void lcd_print(const char *s) {
    while (*s) lcd_putc(*s++);
}

void lcd_backlight(bool on) {
    backlightOn = on;
    expander_write(on ? PIN_BL : 0);
}
