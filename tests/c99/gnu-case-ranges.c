/* GNU case ranges `case A ... B:` (expanded to one label per value by
 * decl.c caserange(); `...` is now a single lexer token). */
#include <stdio.h>
static int f(int x){ switch(x){ case 1 ... 5: return 1; case 10 ... 12: case 20: return 2; case -3 ... -1: return 3; default: return 0; } }
static int g(unsigned char c){ switch(c){ case 'a' ... 'z': return 1; case 'A' ... 'Z': return 2; case '0' ... '9': return 3; case 0x80 ... 0xff: return 4; } return 0; }
int main(void){
  int ok = f(1)==1 && f(3)==1 && f(5)==1 && f(6)==0 && f(10)==2 && f(12)==2 && f(20)==2 && f(-2)==3 && f(0)==0 &&
    g('q')==1 && g('Q')==2 && g('7')==3 && g(200)==4 && g('_')==0;
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
