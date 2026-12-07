#ifndef ALEF_MPATOF_H
#define ALEF_MPATOF_H

/*
 * Convert a decimal floating-point literal string to double.
 * Accepts [+-]d*[.]d*[e[+-]d*], with leading spaces/tabs tolerated
 * before the sign and between the sign and the exponent digits
 * (matching the original Plan9 alef lexer's grammar, not strtod()'s).
 * Returns 0 on success, 1 on malformed input or overflow.
 */
int mpatof(char *s, double *d);

#endif
