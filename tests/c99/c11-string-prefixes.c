/* C11 string/char prefixes: u8"" (UTF-8), u"" (char16_t), U"" (char32_t),
 * u'x' / U'x'. */
#include <stdio.h>
#include <string.h>
#include <uchar.h>
int main(void){
  const char *s = u8"ç€";
  char a[] = u8"ab";
  char16_t w16[] = u"aç€";
  char32_t w32[] = U"aç€";
  const char16_t *p16 = u"xy";
  int u = u'ç', U4 = U'€';
  int ok = strlen(s) == 5 && (unsigned char)s[0] == 0xc3 && sizeof a == 3 &&
    sizeof w16 == 8 && w16[1] == 0xe7 && w16[2] == 0x20ac && w16[3] == 0 &&
    sizeof w32 == 16 && w32[2] == 0x20ac && p16[1] == 'y' && u == 0xe7 && U4 == 0x20ac;
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
