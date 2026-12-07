/* `byte`/`uint`/... are Alef type keywords; C code declares them as its
 * own names (LPeg's lptypes.h: `typedef unsigned char byte;`). */
typedef unsigned char byte;
typedef unsigned int uint;
typedef long lint;
static int sint = 3;
static byte buf[4] = { 1, 2, 3, 250 };
static uint twice(uint x){ return 2 * x; }
int main(void){
  lint l = 5;
  byte *p = buf;
  return sizeof(byte) == 1 && sizeof(uint) == 4 && p[3] == 250 &&
    twice(21) == 42 && l + sint == 8 ? 0 : 1;
}
