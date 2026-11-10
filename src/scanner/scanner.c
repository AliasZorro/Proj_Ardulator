/*
 * I2C scanner for the Arduino Uno (plain C, no Arduino core).
 *
 * Wiring: SDA = A4, SCL = A5. Results are sent over USB serial at 9600 baud.
 * Build it with the "scanner" environment and open the Serial Monitor.
 */
#include <avr/io.h>
#include <stdbool.h>
#include <stdint.h>

#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#include <util/delay.h>

#define BAUD 9600UL

/* ---------- Serial output ---------- */
static void uart_init(void) {
    UBRR0  = (uint16_t)(F_CPU / 16 / BAUD - 1);
    UCSR0B = (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);          /* 8 data bits, no parity, 1 stop bit */
}

static void uart_putc(char c) {
    while (!(UCSR0A & (1 << UDRE0))) {}
    UDR0 = (uint8_t)c;
}

static void uart_print(const char *s) {
    while (*s) uart_putc(*s++);
}

static void uart_hex(uint8_t v) {
    static const char digits[] = "0123456789ABCDEF";
    uart_print("0x");
    uart_putc(digits[v >> 4]);
    uart_putc(digits[v & 0x0F]);
}

/* ---------- I2C (with timeouts so a broken bus cannot hang the scanner) ---------- */
static bool twi_wait(void) {
    uint16_t timeout = 0xFFFF;
    while (!(TWCR & (1 << TWINT))) {
        if (--timeout == 0) return false;
    }
    return true;
}

static void twi_stop(void) {
    TWCR = (1 << TWINT) | (1 << TWEN) | (1 << TWSTO);
    uint16_t timeout = 0xFFFF;
    while ((TWCR & (1 << TWSTO)) && --timeout) {}
}

/* Returns 1 = device answered, 0 = nobody there, -1 = bus error */
static int probe(uint8_t addr) {
    TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);    /* START */
    if (!twi_wait()) return -1;

    TWDR = (uint8_t)(addr << 1);                          /* address + write bit */
    TWCR = (1 << TWINT) | (1 << TWEN);
    if (!twi_wait()) { twi_stop(); return -1; }

    uint8_t status = TWSR & 0xF8;
    twi_stop();
    return status == 0x18;                                /* 0x18 = address acknowledged */
}

int main(void) {
    uart_init();

    PORTC |= (1 << PC4) | (1 << PC5);                     /* internal pull-ups */
    TWSR = 0;
    TWBR = (uint8_t)(((F_CPU / 100000UL) - 16) / 2);      /* 100 kHz */

    _delay_ms(500);
    uart_print("\r\nI2C scanner (SDA = A4, SCL = A5)\r\n");

    for (;;) {
        uint8_t found = 0;
        bool busError = false;

        uart_print("Scanning...\r\n");
        for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
            int r = probe(addr);
            if (r < 0) { busError = true; break; }
            if (r > 0) {
                uart_print("  Found device at ");
                uart_hex(addr);
                uart_print("\r\n");
                found++;
            }
        }

        if (busError) {
            uart_print("  BUS ERROR: SDA or SCL seems stuck or shorted. Check the wiring.\r\n");
        } else if (found == 0) {
            uart_print("  No devices found. Check SDA/SCL (A4/A5), VCC (5V) and GND.\r\n");
        } else {
            uart_print("  Put this address in LCD_I2C_ADDR (lcd_i2c.h).\r\n");
        }

        _delay_ms(2000);
    }
}
