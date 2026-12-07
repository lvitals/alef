/* CP/M FCB-backed stdio: create, buffered write, reopen, seek, update and
 * append.  The test deliberately uses an 8.3 uppercase-neutral name.
 * expect: 0
 */
#include <stdio.h>
#include <string.h>

int main(void)
{
	FILE *f;
	char b[32];
	size_t n;

	f = fopen("ALEFFILE.TMP", "w");
	if (!f) return 1;
	if (fwrite("hello", 1, 5, f) != 5 || fclose(f)) return 2;
	f = fopen("aleffile.tmp", "r+");
	if (!f) return 3;
	memset(b, 0, sizeof b);
	if (fread(b, 1, sizeof b, f) != 5 || strcmp(b, "hello")) return 4;
	if (fseek(f, 1, SEEK_SET) || fwrite("A", 1, 1, f) != 1 || fclose(f)) return 5;
	f = fopen("ALEFFILE.TMP", "a");
	if (!f || fwrite("!\n", 1, 2, f) != 2 || fclose(f)) return 6;
	f = fopen("ALEFFILE.TMP", "r");
	if (!f) return 7;
	memset(b, 0, sizeof b);
	n = fread(b, 1, sizeof b, f);
	/* Validate the file, not merely the return values of its writes:
	 * exact data, exact logical length, position and EOF after the CP/M
	 * text marker in the final physical 128-byte record. */
	if (n != 7 || memcmp(b, "hAllo!\n", 7) || ftell(f) != 7) return 8;
	if (fgetc(f) != EOF || !feof(f)) return 9;
	if (fclose(f)) return 10;
	return 0;
}
