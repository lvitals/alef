/* __attribute__((packed)) (before or after the body, typedef, union),
 * __attribute__((aligned(N))) on members/variables/types, _Alignas(N|type)
 * and alignas: sizes, offsets and addresses identical to gcc. Automatic
 * variables are limited to the 16-byte stack alignment (larger is an
 * error). */
#include <stdio.h>
#include <stddef.h>
#include <stdalign.h>
struct __attribute__((packed)) P { char c; int i; short s; };
struct Q { char c; int i; } __attribute__((packed));
typedef struct { char c; long l; } __attribute__((packed)) R;
struct A { char c; int x __attribute__((aligned(16))); };
struct B { char c; _Alignas(8) char d; };
struct C { char c; } __attribute__((aligned(32)));
union U { char c; int i; } __attribute__((packed));
struct PP { char c; struct P p; int tail; };
static char g1[3] __attribute__((aligned(64)));
_Alignas(128) static int g2;
alignas(32) char g3[5];
int main(void){
  struct P p = {1, 0x12345678, 7};
  alignas(16) char loc[3];
  _Alignas(double) char loc2;
  struct Q q[2];
  q[1].i = 99;
  printf("%d %d %d %d %d %d %d %d %d %d\n", (int)sizeof(struct P), (int)sizeof(struct Q), (int)sizeof(R),
    (int)sizeof(struct A), (int)offsetof(struct A, x), (int)offsetof(struct B, d), (int)sizeof(struct C),
    (int)sizeof(union U), (int)sizeof(struct PP), (int)offsetof(struct PP, tail));
  int ok = sizeof(struct P) == 7 && sizeof(struct Q) == 5 && sizeof(R) == 9 && offsetof(struct A, x) == 16 &&
    sizeof(struct A) == 32 && offsetof(struct B, d) == 8 && sizeof(struct C) == 32 && _Alignof(struct C) == 32 &&
    p.i == 0x12345678 && p.s == 7 && q[1].i == 99 && sizeof(union U) == 4 &&
    ((unsigned long)g1 % 64) == 0 && ((unsigned long)&g2 % 128) == 0 && ((unsigned long)g3 % 32) == 0 &&
    ((unsigned long)loc % 16) == 0 && ((unsigned long)&loc2 % 8) == 0 && _Alignof(struct P) == 1;
  printf("%s\n", ok ? "ok" : "bad");
  return !ok;
}
