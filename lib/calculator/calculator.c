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

#define CALC_PI     3.14159265358979323846
#define TRIG_LIMIT  1e-6      /* |cos| or |sin| below this => tg / ctg undefined */

/* Functions are kept on the operator stack under a one-letter code */
#define F_SIN 'S'
#define F_COS 'C'
#define F_TG  'T'
#define F_CTG 'G'

typedef struct {
    const char *name;
    char        code;
} FunctionName;

static const FunctionName functionNames[] = {
    {"sin", F_SIN}, {"cos", F_COS},
    {"tg",  F_TG},  {"tan", F_TG},
    {"ctg", F_CTG}, {"cot", F_CTG}
};
#define FUNCTION_COUNT (sizeof functionNames / sizeof functionNames[0])

/* ---------- Internal state (hidden from users of the library) ---------- */
static double     numStack[CALC_STACK_MAX];
static int        numTop = -1;

static char       opStack[CALC_STACK_MAX];
static int        opTop = -1;

static CalcStatus status = CALC_OK;
static AngleMode  angleMode = CALC_RADIANS;

/* Remembers the first error that happened */
static void fail(CalcStatus s) {
    if (status == CALC_OK) status = s;
}

/* ---------- Angle mode ---------- */
void calc_set_angle_mode(AngleMode mode) { angleMode = mode; }
AngleMode calc_get_angle_mode(void)      { return angleMode; }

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
    return 0;                   /* '(' and function codes */
}

int isOperator(char c) {
    return c == '+' || c == '-' || c == '*' || c == '/' || c == '^';
}

static bool isFunctionCode(char c) {
    return c == F_SIN || c == F_COS || c == F_TG || c == F_CTG;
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

/* Applies a function to its argument, honouring the angle mode */
static double applyFunction(char f, double x) {
    if (angleMode == CALC_DEGREES) x = x * (CALC_PI / 180.0);

    switch (f) {
        case F_SIN: return sin(x);
        case F_COS: return cos(x);
        case F_TG: {
            double c = cos(x);
            if (fabs(c) < TRIG_LIMIT) { fail(CALC_ERR_MATH); return 0; }   /* e.g. tg(90 deg) */
            return sin(x) / c;
        }
        case F_CTG: {
            double s = sin(x);
            if (fabs(s) < TRIG_LIMIT) { fail(CALC_ERR_MATH); return 0; }   /* e.g. ctg(0) */
            return cos(x) / s;
        }
    }
    fail(CALC_ERR_SYNTAX);
    return 0;
}

/* True if the previous token ends a value, so a new value implies a '*' */
static bool endsValue(char prev) {
    return isdigit((unsigned char)prev) || prev == '.' || prev == ')' || prev == 'i';
}

/* Inserts an implicit multiplication: 2(3), (1)(2), 2pi, 3sin(1) */
static void implicitMultiply(char prev) {
    if (endsValue(prev)) {
        applyWhileHigher(precedence('*'));
        pushOp('*');
    }
}

/* ---------- Evaluation ---------- */
CalcStatus evaluate(const char *expr, double *result) {
    numTop = -1;
    opTop  = -1;
    status = CALC_OK;

    int  i    = 0;
    char prev = 0;   /* last character of the previous token ('i' means pi) */

    while (expr[i] && status == CALC_OK) {
        char c = expr[i];

        if (isspace((unsigned char)c)) { i++; continue; }

        /* --- opening parenthesis --- */
        if (c == '(') {
            implicitMultiply(prev);
            pushOp('(');
            prev = c;
            i++;
            continue;
        }

        /* --- the constant pi and the functions --- */
        if (isalpha((unsigned char)c)) {
            if (strncmp(expr + i, "pi", 2) == 0) {
                implicitMultiply(prev);
                pushNum(CALC_PI);
                prev = 'i';
                i += 2;
                continue;
            }

            char   code = 0;
            size_t nameLen = 0;
            for (size_t f = 0; f < FUNCTION_COUNT; f++) {
                size_t n = strlen(functionNames[f].name);
                if (strncmp(expr + i, functionNames[f].name, n) == 0) {
                    code = functionNames[f].code;
                    nameLen = n;
                    break;
                }
            }
            if (!code) { fail(CALC_ERR_INVALID_CHAR); break; }

            i += (int)nameLen;
            while (isspace((unsigned char)expr[i])) i++;
            if (expr[i] != '(') { fail(CALC_ERR_SYNTAX); break; }   /* "sin 5" */
            i++;

            implicitMultiply(prev);
            pushOp(code);          /* the function waits under its '(' */
            pushOp('(');
            prev = '(';
            continue;
        }

        /* --- number, possibly with a unary minus --- */
        bool negative = false;
        bool isNumber = isdigit((unsigned char)c) || c == '.';

        if (c == '-' && (prev == 0 || prev == '(' || isOperator(prev))) {
            int k = i + 1;
            while (isspace((unsigned char)expr[k])) k++;

            if (expr[k] == '(' || isalpha((unsigned char)expr[k])) {
                /* -(...), -pi, -sin(...)  are treated as  -1 * (...)  */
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

            if (!negative && (prev == ')' || prev == 'i')) {
                implicitMultiply(prev);                      /* (2)3 or pi2 */
            }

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

            /* was this parenthesis the argument of a function? */
            if (opTop >= 0 && isFunctionCode(opStack[opTop])) {
                char   f = popOp();
                double x = popNum();
                if (status == CALC_OK) pushNum(applyFunction(f, x));
            }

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
