/* `wchar_t s[] = L"..."`: one element per wide character, not per byte.
 * The initializer used to be expanded byte by byte (L"ab" became a
 * 12-element array whose only correct element was the first). */
#include <stdio.h>
#include <wchar.h>

static wchar_t g[] = L"çab";
struct M { int k; wchar_t w[4]; };

int main(void)
{
	wchar_t s[] = L"ab";
	wchar_t f[8] = L"xy";
	struct M m = { 1, L"zã" };
	char c[] = "abc";

	if (sizeof s / sizeof s[0] != 3 || s[0] != L'a' || s[1] != L'b' || s[2] != 0) {
		printf("local: n=%d\n", (int)(sizeof s / sizeof s[0]));
		return 1;
	}
	if (sizeof g / sizeof g[0] != 4 || g[0] != 0xe7 || g[2] != L'b' || wcslen(g) != 3) {
		printf("global: n=%d\n", (int)(sizeof g / sizeof g[0]));
		return 1;
	}
	if (f[0] != L'x' || f[1] != L'y' || f[2] != 0 || f[7] != 0) {
		printf("sized\n");
		return 1;
	}
	if (m.w[0] != L'z' || m.w[1] != 0xe3 || m.w[2] != 0) {
		printf("member\n");
		return 1;
	}
	if (sizeof c != 4 || c[2] != 'c') {
		printf("char\n");
		return 1;
	}
	printf("ok\n");
	return 0;
}
