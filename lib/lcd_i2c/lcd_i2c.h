#ifndef LCD_I2C_H
#define LCD_I2C_H

#include <stdbool.h>
#include <stdint.h>

/**
 * 16x2 HD44780 LCD behind a PCF8574 I2C backpack, using the ATmega328P's
 * hardware I2C (TWI): SDA = A4, SCL = A5. No Arduino core needed.
 */

#ifndef LCD_I2C_ADDR
#define LCD_I2C_ADDR 0x27      /* 7-bit address */
#endif

void lcd_init(void);
void lcd_clear(void);
void lcd_set_cursor(uint8_t col, uint8_t row);
void lcd_putc(char c);
void lcd_print(const char *s);
void lcd_backlight(bool on);

#endif /* LCD_I2C_H */
