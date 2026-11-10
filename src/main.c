#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "calculator.h"
#include "keypad.h"
#include "lcd_i2c.h"

#define EXPR_MAX   65      /* 64 characters + terminator */
#define LCD_COLS   16
#define RESULT_MAX 14      /* columns 14 and 15 of row 2 show the RAD/DEG and SHIFT flags */

/*
 * Key layout (keypad characters):
 *
 *   1  2  3  +        '*' = SHIFT,  '#' = equals
 *   4  5  6  -
 *   7  8  9  *  (x)   SHIFT, then:
 *   *  0  #  /           1 = .      2 = (     3 = )     4 = ^
 * 
 *                        5 = backspace       0 = clear all
 * 
 *                        6 = sin(   7 = cos(   8 = tg(   9 = ctg(
 * 
 *                        A (+) = pi          B (-) = switch RAD / DEG
 *
 * NOTE: when calculating sin(pi)||cos(pi) etc. you should use Radians, otherwise you won't get the desired result
 * 
 * Row 2 of the display: result (or error), 'R' or 'D' = radians / degrees,
 * 'S' = SHIFT is active.
 */

/* ---------- UI state ---------- */
static char       expr[EXPR_MAX] = "";
static int        len = 0;
static bool       shiftMode = false;
static bool       showingResult = false;
static CalcStatus lastStatus = CALC_OK;
static char       resultStr[RESULT_MAX + 1] = "";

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

    if (n > RESULT_MAX) {               /* does not fit on the display */
        lastStatus = CALC_ERR_MATH;
        return;
    }
    strcpy(resultStr, tmp);
}

/* Short error texts that fit in the result area */
static const char *shortError(CalcStatus s) {
    switch (s) {
        case CALC_ERR_SYNTAX:       return "Syntax error";
        case CALC_ERR_INVALID_CHAR: return "Invalid input";
        case CALC_ERR_PAREN:        return "Paren error";
        case CALC_ERR_DIV_ZERO:     return "Divide by 0";
        case CALC_ERR_MATH:         return "Math error";
        case CALC_ERR_OVERFLOW:     return "Too long";
        default:                    return "Error";
    }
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

    /* row 1: last 16 characters of the expression */
    int start = (len > LCD_COLS) ? len - LCD_COLS : 0;
    fillLine(line, expr + start);
    lcd_set_cursor(0, 0);
    lcd_print(line);

    /* row 2: result or error, angle unit, shift flag */
    const char *text = "";
    if (showingResult)
        text = (lastStatus == CALC_OK) ? resultStr : shortError(lastStatus);
    fillLine(line, text);
    line[LCD_COLS - 2] = (calc_get_angle_mode() == CALC_DEGREES) ? 'D' : 'R';
    line[LCD_COLS - 1] = shiftMode ? 'S' : ' ';
    lcd_set_cursor(0, 1);
    lcd_print(line);
}

static void clearAll(void) {
    len = 0;
    expr[0] = '\0';
    showingResult = false;
    lastStatus = CALC_OK;
}

/* Called before new input: after a result, either continue from it or start over */
static void prepareInput(char first) {
    if (!showingResult) return;

    if (isOperator(first) && lastStatus == CALC_OK) {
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

static void addChar(char c) {
    prepareInput(c);
    if (len < EXPR_MAX - 1) {
        expr[len++] = c;
        expr[len] = '\0';
    }
}

/* Adds a whole token such as "sin(" or "pi"; ignored if it does not fit */
static void addText(const char *text) {
    prepareInput(text[0]);
    int n = (int)strlen(text);
    if (len + n > EXPR_MAX - 1) return;
    strcpy(expr + len, text);
    len += n;
}

/* Backspace removes a whole token ("sin(", "pi", ...) or a single character */
static void backspace(void) {
    if (showingResult) { clearAll(); return; }

    /* "ctg(" must be checked before "tg(", because it ends with it */
    static const char *const tokens[] = {"sin(", "cos(", "ctg(", "tg(", "pi"};
    for (uint8_t t = 0; t < sizeof tokens / sizeof tokens[0]; t++) {
        int n = (int)strlen(tokens[t]);
        if (len >= n && strcmp(expr + len - n, tokens[t]) == 0) {
            len -= n;
            expr[len] = '\0';
            return;
        }
    }
    if (len > 0) expr[--len] = '\0';
}

static void calculate(void) {
    if (len == 0) return;

    double r;
    lastStatus = evaluate(expr, &r);
    showingResult = true;
    if (lastStatus == CALC_OK) formatResult(r);
}

static void toggleAngleMode(void) {
    calc_set_angle_mode(calc_get_angle_mode() == CALC_RADIANS ? CALC_DEGREES : CALC_RADIANS);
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
            case '1': addChar('.');      break;
            case '2': addChar('(');      break;
            case '3': addChar(')');      break;
            case '4': addChar('^');      break;
            case '5': backspace();       break;
            case '0': clearAll();        break;
            case '6': addText("sin(");   break;
            case '7': addText("cos(");   break;
            case '8': addText("tg(");    break;
            case '9': addText("ctg(");   break;
            case 'A': addText("pi");     break;
            case 'B': toggleAngleMode(); break;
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
