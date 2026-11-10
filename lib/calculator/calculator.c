#include "calculator.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef __AVR__
  #define NUM_BUF 16     /* max 15 characters per number on the Uno */
#else
  #define NUM_BUF 64
#endif

/* ---------- Internal state (hidden from users of the library) ---------- */
static double     numStack[CALC_STACK_MAX];
static int        numTop = -1;

static char       opStack[CALC_STACK_MAX];
static int        opTop = -1;

static CalcStatus status = CALC_OK;

/* Remembers the first error that happened */
static void fail(CalcStatus s) {
    if (status == CALC_OK) status = s;
}

/* ---------- Stacks ---------- */
static void pushNum(double x) {
    if (numTop >= CALC_STACK_MAX - 1) { fail(CALC_ERR_OVERFLOW); return; }
    numStack[++numTop] = x;
}

static double popNum(void) {
    if (numTop < 0) { fail(CALC_ERR_SYNTAX); return 0; }
    return numStack[numTop--];
}

static void pushOp(char x) {
    if (opTop >= CALC_STACK_MAX - 1) { fail(CALC_ERR_OVERFLOW); return; }
    opStack[++opTop] = x;
}

static char popOp(void) {
    if (opTop < 0) { fail(CALC_ERR_SYNTAX); return 0; }
    return opStack[opTop--];
}

/* ---------- Public helpers ---------- */
int precedence(char op) {
    if (op == '+' || op == '-') return 1;
    if (op == '*' || op == '/') return 2;
    if (op == '^')              return 3;
    return 0;
}

int isOperator(char c) {
    return c == '+' || c == '-' || c == '*' || c == '/' || c == '^';
}

/* ---------- Operation application ---------- */
static void applyOp(void) {
    double b  = popNum();
    double a  = popNum();
    char   op = popOp();
    if (status != CALC_OK) return;

    switch (op) {
        case '+': pushNum(a + b); break;
        case '-': pushNum(a - b); break;
        case '*': pushNum(a * b); break;
        case '/':
            if (b == 0) { fail(CALC_ERR_DIV_ZERO); return; }
            pushNum(a / b);
            break;
        case '^': pushNum(pow(a, b)); break;
        default:  fail(CALC_ERR_SYNTAX);
    }
}

/* Applies stacked operators while they bind at least as tight as `prec` */
static void applyWhileHigher(int prec) {
    while (opTop >= 0 && status == CALC_OK && precedence(opStack[opTop]) >= prec) {
        applyOp();
    }
}

/* ---------- Evaluation ---------- */
CalcStatus evaluate(const char *expr, double *result) {
    numTop = -1;
    opTop  = -1;
    status = CALC_OK;

    int  i    = 0;
    char prev = 0;   /* previous non-space character */

    while (expr[i] && status == CALC_OK) {
        char c = expr[i];

        if (isspace((unsigned char)c)) { i++; continue; }

        /* --- opening parenthesis --- */
        if (c == '(') {
            /* implicit multiplication: 2(3) or (1)(2) or 2.(3) */
            if (isdigit((unsigned char)prev) || prev == ')' || prev == '.') {
                applyWhileHigher(precedence('*'));
                pushOp('*');
            }
            pushOp('(');
            prev = c;
            i++;
            continue;
        }

        /* --- number, possibly with a unary minus --- */
        bool negative = false;
        bool isNumber = isdigit((unsigned char)c) || c == '.';

        if (c == '-' && (prev == 0 || prev == '(' || isOperator(prev))) {
            int k = i + 1;
            while (isspace((unsigned char)expr[k])) k++;

            if (expr[k] == '(') {
                /* -(...)  is treated as  -1 * (...)  */
                pushNum(-1);
                pushOp('*');
                prev = '*';
                i = k;
                continue;
            }
            if (isdigit((unsigned char)expr[k]) || expr[k] == '.') {
                negative = true;
                isNumber = true;
                i = k;
            } else {
                fail(CALC_ERR_SYNTAX);
                break;
            }
        }

        if (isNumber) {
            char buf[NUM_BUF];
            int  j = 0;

            if (negative) buf[j++] = '-';
            while ((isdigit((unsigned char)expr[i]) || expr[i] == '.') && j < NUM_BUF - 1) {
                buf[j++] = expr[i++];
            }
            buf[j] = '\0';

            if (isdigit((unsigned char)expr[i]) || expr[i] == '.') {
                fail(CALC_ERR_OVERFLOW);        /* number too long */
                break;
            }

            char *end;
            double value = strtod(buf, &end);
            if (*end != '\0' || end == buf) {   /* e.g. "1.2.3" or "." */
                fail(CALC_ERR_SYNTAX);
                break;
            }

            pushNum(value);
            prev = expr[i - 1];
            continue;
        }

        /* --- closing parenthesis --- */
        if (c == ')') {
            while (opTop >= 0 && opStack[opTop] != '(' && status == CALC_OK) {
                applyOp();
            }
            if (status != CALC_OK) break;
            if (opTop < 0) { fail(CALC_ERR_PAREN); break; }   /* no matching '(' */
            popOp();
            prev = c;
            i++;
            continue;
        }

        /* --- operator --- */
        if (isOperator(c)) {
            /* '^' is right-associative: 2^3^2 = 2^(3^2) */
            applyWhileHigher(c == '^' ? precedence(c) + 1 : precedence(c));
            pushOp(c);
            prev = c;
            i++;
            continue;
        }

        fail(CALC_ERR_INVALID_CHAR);
    }

    /* apply what is left */
    while (opTop >= 0 && status == CALC_OK) {
        if (opStack[opTop] == '(') { fail(CALC_ERR_PAREN); break; }   /* unclosed '(' */
        applyOp();
    }

    double value = popNum();
    if (status == CALC_OK && numTop != -1) fail(CALC_ERR_SYNTAX);     /* leftover numbers */
    if (status == CALC_OK && (isnan(value) || isinf(value))) fail(CALC_ERR_MATH);

    if (status == CALC_OK && result) *result = value;
    return status;
}

const char *calc_error_message(CalcStatus s) {
    switch (s) {
        case CALC_OK:               return "OK";
        case CALC_ERR_SYNTAX:       return "Syntax error";
        case CALC_ERR_INVALID_CHAR: return "Invalid input";
        case CALC_ERR_PAREN:        return "Mismatched parentheses";
        case CALC_ERR_DIV_ZERO:     return "Division by zero";
        case CALC_ERR_MATH:         return "Math error";
        case CALC_ERR_OVERFLOW:     return "Expression too long";
    }
    return "Unknown error";
}
