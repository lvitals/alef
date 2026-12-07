/* A switch with more than 64 cases - lvm.c's own real trigger,
 * unmodified Lua 5.4: luaV_execute()'s main switch(GET_OPCODE(i))
 * dispatches all 85 real VM opcodes (lopcodes.h's own OP_* enum) in
 * ONE switch when built without a computed-goto jump table (this
 * project's own C99 subset - no GCC-only &&label extension here).
 *
 * OSWITCH (native.c) collects every case into a fixed-size stack
 * array before choosing a jump table for dense ranges or a linear
 * compare chain for sparse ones. This contiguous range exercises the
 * table path as well as the capacity needed by real VM dispatch.
 *
 * Expected: sums 0..69 (2415), taken mod 256 (111), so the exit code
 * stays a single byte - every case (not just a handful) must
 * actually run for the right total. */
extern void exit(int);

void main(void)
{
	int r;
	int n;

	r = 0;
	for(n = 0; n < 70; n = n + 1) {
		switch(n) {
	case 0: r = r + 0; break;
	case 1: r = r + 1; break;
	case 2: r = r + 2; break;
	case 3: r = r + 3; break;
	case 4: r = r + 4; break;
	case 5: r = r + 5; break;
	case 6: r = r + 6; break;
	case 7: r = r + 7; break;
	case 8: r = r + 8; break;
	case 9: r = r + 9; break;
	case 10: r = r + 10; break;
	case 11: r = r + 11; break;
	case 12: r = r + 12; break;
	case 13: r = r + 13; break;
	case 14: r = r + 14; break;
	case 15: r = r + 15; break;
	case 16: r = r + 16; break;
	case 17: r = r + 17; break;
	case 18: r = r + 18; break;
	case 19: r = r + 19; break;
	case 20: r = r + 20; break;
	case 21: r = r + 21; break;
	case 22: r = r + 22; break;
	case 23: r = r + 23; break;
	case 24: r = r + 24; break;
	case 25: r = r + 25; break;
	case 26: r = r + 26; break;
	case 27: r = r + 27; break;
	case 28: r = r + 28; break;
	case 29: r = r + 29; break;
	case 30: r = r + 30; break;
	case 31: r = r + 31; break;
	case 32: r = r + 32; break;
	case 33: r = r + 33; break;
	case 34: r = r + 34; break;
	case 35: r = r + 35; break;
	case 36: r = r + 36; break;
	case 37: r = r + 37; break;
	case 38: r = r + 38; break;
	case 39: r = r + 39; break;
	case 40: r = r + 40; break;
	case 41: r = r + 41; break;
	case 42: r = r + 42; break;
	case 43: r = r + 43; break;
	case 44: r = r + 44; break;
	case 45: r = r + 45; break;
	case 46: r = r + 46; break;
	case 47: r = r + 47; break;
	case 48: r = r + 48; break;
	case 49: r = r + 49; break;
	case 50: r = r + 50; break;
	case 51: r = r + 51; break;
	case 52: r = r + 52; break;
	case 53: r = r + 53; break;
	case 54: r = r + 54; break;
	case 55: r = r + 55; break;
	case 56: r = r + 56; break;
	case 57: r = r + 57; break;
	case 58: r = r + 58; break;
	case 59: r = r + 59; break;
	case 60: r = r + 60; break;
	case 61: r = r + 61; break;
	case 62: r = r + 62; break;
	case 63: r = r + 63; break;
	case 64: r = r + 64; break;
	case 65: r = r + 65; break;
	case 66: r = r + 66; break;
	case 67: r = r + 67; break;
	case 68: r = r + 68; break;
	case 69: r = r + 69; break;
		default: break;
		}
	}
	exit(r % 256);
}
