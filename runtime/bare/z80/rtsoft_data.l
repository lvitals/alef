/*
 * The Z80 backend's own wide-value scratch cells (native.c emits
 * direct `ld __z80_acc,hl`-style memory references to these, not just
 * calls into rtsoft_long.l/rtsoft_float.l - a narrow value is widened
 * to 64 bits there too).
 * Kept as their own archive member, split out of the old monolithic
 * rtsoft.l, so this ~24-byte definition is all a program pays for
 * when it references __z80_acc/op/tmp without needing any full
 * long/float runtime routine linked in too.
 */
typedef unsigned char u8;

u8 __z80_acc[8];
u8 __z80_op[8];
u8 __z80_tmp[8];

/* The 8080 backend's frame pointer (backend/8080/i8080.c): the 8080 has
 * no IX, so every function saves this on the stack and points it at its
 * frame, the way the Z80 pushes IX. */
u8 __z80_fp[2];
