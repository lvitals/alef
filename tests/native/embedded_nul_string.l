/* A string literal containing a real embedded `\0` escape (not just
 * the trailing terminator every literal already gets for free) -
 * lex.c's own eatstring() tracked the real byte count correctly while
 * building the literal (`cnt`, incremented once per real byte,
 * escchar()'d `\0` included), but then re-derived the STORED length
 * via `strlen(buf)+1` - stopping at the first NUL byte regardless of
 * where it actually falls, silently truncating the string's own
 * tracked length (and therefore its later `sizeof()`) down to
 * whatever came before it. `strdup(buf)` (building the stored bytes
 * themselves) had the identical bug, using its own internal strlen().
 *
 * Found via unmodified Lua 5.4's own lutf8lib.c: `#define UTF8PATT
 * "[\0-\x7F\xC2-\xFD][\x80-\xBF]*"` (`\0` right after the opening
 * bracket, deliberately - a valid Lua pattern character class
 * covering byte value 0) - stored as length 2 ("[" plus the real
 * terminator) instead of the correct 15, silently truncating
 * `utf8.charpattern` down to a single unclosed `[`.
 *
 * Expected: exit(14) - sizeof(buf)/sizeof(char) - 1, the literal's
 * own real byte count with the embedded \0 correctly counted as one
 * ordinary byte, not a premature end. */
extern void exit(int);

#define UTF8PATT "[\0-\x7F\xC2-\xFD][\x80-\xBF]*"

void main(void)
{
	char buf[] = UTF8PATT;
	int len;

	len = (int)(sizeof(buf)/sizeof(char) - 1);
	exit(len);
}
