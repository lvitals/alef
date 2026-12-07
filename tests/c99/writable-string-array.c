/* An array initialised from a string literal is writable unless it is
 * const (vix-menu's `static char text[BUFSIZ] = ""` used to land in
 * read-only data and fault on the first keystroke). */
#include <string.h>
static char text[8192] = "";
static char buf[16] = "hello";
char gbuf[] = "world";
static const char ro[] = "const";
int main(void){
  memmove(&text[1], &text[0], sizeof text - 1);
  text[0] = 'a';
  buf[0] = 'H';
  strcat(buf, "!");
  gbuf[0] = 'W';
  return strcmp(text, "a") == 0 && strcmp(buf, "Hello!") == 0 &&
    strcmp(gbuf, "World") == 0 && strcmp(ro, "const") == 0 ? 0 : 1;
}
