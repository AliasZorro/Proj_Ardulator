#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "calculator.h"
#include "keypad.h"
#include "lcd_i2c.h"

#define EXPR_MAX 33        /* 32 characters + terminator */
#define LCD_COLS 16

/*
 * Key layout (keypad characters):
 *
 *   1  2  3  +        SHIFT (*) then:  1 = .    2 = (    3 = )
 *   4  5  6  -                         4 = ^    5 = backspace
 *   7  8  9  *  (x)                    0 = clear all
 *   *  0  #  /        '#' = equals, '*' = SHIFT
 */

/* ---------- UI state ---------- */
static char       expr[EXPR_MAX] = "";
static int        len = 0;
static bool       shiftMode = false;
static bool       showingResult = false;
static CalcStatus lastStatus = CALC_OK;
static char       resultStr[LCD_COLS + 1] = "";

static void formatResult(double v) {
    char tmp[48];
    dtostrf(v, 1, 4, tmp);

    /* trim trailing zeros and a trailing '.' */
    int n = (int)strlen(tmp);
    if (strchr(tmp, '.')) {
        while (n > 0 && tmp[n - 1] == '0') tmp[--n] = '\0';
        if (n > 0 && tmp[n - 1] == '.')    tmp[--n] = '\0';
    }
    if (strcmp(tmp, "-0") == 0) { strcpy(tmp, "0"); n = 1; }

    if (n > LCD_COLS) {                 /* does not fit on the display */
        lastStatus = CALC_ERR_MATH;
        return;
    }
    strcpy(resultStr, tmp);
}

/* Copies src into dst, padded with spaces to a full LCD row */
static void fillLine(char *dst, const char *src) {
    int i = 0;
    while (i < LCD_COLS && src[i]) { dst[i] = src[i]; i++; }
    while (i < LCD_COLS) dst[i++] = ' ';
    dst[LCD_COLS] = '\0';
}

static void refresh(void) {
    char line[LCD_COLS + 1];

    /* row 0: last 16 characters of the expression */
    int start = (len > LCD_COLS) ? len - LCD_COLS : 0;
    fillLine(line, expr + start);
    lcd_set_cursor(0, 0);
    lcd_print(line);

    /* row 1: result or error, plus the shift indicator */
    const char *text = "";
    if (showingResult)
        text = (lastStatus == CALC_OK) ? resultStr : calc_error_message(lastStatus);
    fillLine(line, text);
    if (shiftMode) line[LCD_COLS - 1] = 'S';
    lcd_set_cursor(0, 1);
    lcd_print(line);
}

static void clearAll(void) {
    len = 0;
    expr[0] = '\0';
    showingResult = false;
    lastStatus = CALC_OK;
}

static void addChar(char c) {
    if (showingResult) {
        if (isOperator(c) && lastStatus == CALC_OK) {
            /* continue from the previous result */
            strncpy(expr, resultStr, EXPR_MAX - 1);
            expr[EXPR_MAX - 1] = '\0';
            len = (int)strlen(expr);
        } else {
            len = 0;
            expr[0] = '\0';
        }
        showingResult = false;
        lastStatus = CALC_OK;
    }
    if (len < EXPR_MAX - 1) {
        expr[len++] = c;
        expr[len] = '\0';
    }
}

static void calculate(void) {
    if (len == 0) return;

    double r;
    lastStatus = evaluate(expr, &r);
    showingResult = true;
    if (lastStatus == CALC_OK) formatResult(r);
}

static void handleKey(char k) {
    if (k == '*') {                         /* SHIFT toggle */
        shiftMode = !shiftMode;
        return;
    }

    if (k == '#') {                         /* equals */
        shiftMode = false;
        calculate();
        return;
    }

    if (shiftMode) {
        shiftMode = false;
        switch (k) {
            case '1': addChar('.'); break;
            case '2': addChar('('); break;
            case '3': addChar(')'); break;
            case '4': addChar('^'); break;
            case '5':                       /* backspace */
                if (showingResult) clearAll();
                else if (len > 0) expr[--len] = '\0';
                break;
            case '0': clearAll(); break;    /* clear all */
        }
    } else {
        switch (k) {
            case 'A': addChar('+'); break;
            case 'B': addChar('-'); break;
            case 'C': addChar('*'); break;
            case 'D': addChar('/'); break;
            default:  addChar(k);   break;  /* digits 0-9 */
        }
    }
}

int main(void) {
    keypad_init();
    lcd_init();
    refresh();

    for (;;) {
        char k = keypad_get_key();
        if (k) {
            handleKey(k);
            refresh();
        }
    }
}
