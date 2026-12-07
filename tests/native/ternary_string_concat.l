/* Real C's adjacent-string-literal concatenation (`"a" "b"` -> "ab",
 * translation phase 6) used as ONE BRANCH of a ternary expression -
 * lstrlib.c's own real trigger, unmodified Lua 5.4:
 *   const char *format = (n == LUA_MININTEGER)
 *                      ? "0x%" LUA_INTEGER_FRMLEN "x"
 *                      : LUA_INTEGER_FMT;
 *
 * String concatenation is already handled entirely in the LEXER
 * (lex.c's own `if(t == Tstring)` case - Alef's grammar has no rule
 * for two bare Tstring tokens in a row, so the merge has to happen
 * before the parser ever sees them). Separately, the lexer ALSO
 * disambiguates a bare `?` (real C's ternary vs. Alef's own postfix
 * channel-send-ready query, OCSND) by peeking exactly one token past
 * it and pushing that token back for the parser's own next request.
 *
 * These two mechanisms collide: when the token right after `?`
 * happens to be the FIRST piece of a multi-piece string
 * (`"0x%" FRMLEN "x"`), the `?`-disambiguation's own single-token
 * lookahead pushes JUST that first piece (`"0x%"`) back UNMERGED -
 * its own pushback bypasses the string-concatenation code entirely
 * (a flat `if(npush > 0)` early return at the very top of `yylex()`,
 * before any of the token-specific classification/merging logic
 * runs). The parser then receives two bare Tstring tokens back to
 * back (the unmerged first piece, then the second piece read fresh
 * next) - a syntax error ("near symbol 'n'", the token that happened
 * to follow in one real repro), even though a plain `"a" "b"` with no
 * ternary involved already concatenated correctly.
 *
 * Fixed by factoring the merge loop into its own function,
 * mergestrings() (lex.c), and having the `?` disambiguation's own
 * lookahead call it too whenever what it peeked at is itself a
 * Tstring - pushing back BOTH the fully-merged string and whatever
 * token ends its own concatenation run (pushtok[]/pushval[] are
 * sized for exactly two slots already, for precisely this kind of
 * chained lookahead).
 *
 * Expected: the true branch's own concatenated string ("ab") is what
 * actually gets read, not a truncated/wrong piece - 'a' (97). */
extern void exit(int);

void main(void)
{
	char *format;
	long n;

	n = 1;
	format = n ? "a" "b" : "c";
	exit(format[0]);
}
