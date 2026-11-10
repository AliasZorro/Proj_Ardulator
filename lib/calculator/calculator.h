#ifndef CALCULATOR_H
#define CALCULATOR_H

#include <stdbool.h>

/**
 * @brief Expression calculator.
 *
 * Supports: + - * / ^, parentheses, decimals, negative numbers, implicit
 * multiplication (2(3+1), 2pi, 3sin(1)), the constant pi, and the functions
 * sin(x), cos(x), tg(x), ctg(x)  (aliases: tan(x), cot(x)).
 *
 * Trigonometric functions use radians by default; see calc_set_angle_mode().
 *
 * Usage:
 *     double result;
 *     CalcStatus s = evaluate("2*sin(pi/2)", &result);
 *     if (s == CALC_OK) printf("%g\n", result);
 *     else              printf("%s\n", calc_error_message(s));
 */

/* Memory configuration: the Arduino Uno has only 2 KB of RAM, so the
 * stacks are small there. Override with -DCALC_STACK_MAX=... if needed. */
#ifndef CALC_STACK_MAX
  #ifdef __AVR__
    #define CALC_STACK_MAX 16
  #else
    #define CALC_STACK_MAX 256
  #endif
#endif

typedef enum {
    CALC_OK = 0,
    CALC_ERR_SYNTAX,        /* malformed expression, e.g. "2+" or "2 3"        */
    CALC_ERR_INVALID_CHAR,  /* character or name that is not allowed           */
    CALC_ERR_PAREN,         /* mismatched parentheses                          */
    CALC_ERR_DIV_ZERO,      /* division by zero                                */
    CALC_ERR_MATH,          /* undefined result: NaN, infinity, tg(90 deg) ... */
    CALC_ERR_OVERFLOW       /* expression too long or too deeply nested        */
} CalcStatus;

typedef enum {
    CALC_RADIANS = 0,
    CALC_DEGREES
} AngleMode;

/** Selects the unit used by sin, cos, tg and ctg. Default: CALC_RADIANS. */
void calc_set_angle_mode(AngleMode mode);

/** Returns the current angle unit. */
AngleMode calc_get_angle_mode(void);

/**
 * @brief Returns a numerical priority of an operator (1 to 3), 0 if not an operator.
 * @param op Operator character.
 */
int precedence(char op);

/**
 * @brief Checks whether a character is one of + - * / ^
 * @param c Character to check.
 * @return 1 if c is an operator, 0 otherwise.
 */
int isOperator(char c);

/**
 * @brief Evaluates a mathematical expression given as a string.
 * @param expr   Expression typed by the user.
 * @param result Where the result is stored (only valid if CALC_OK is returned).
 * @return CALC_OK on success, otherwise an error code.
 */
CalcStatus evaluate(const char *expr, double *result);

/**
 * @brief Converts a status code into a readable message.
 */
const char *calc_error_message(CalcStatus status);

#endif /* CALCULATOR_H */
