/* A pointer converts to any integer type and back: the address in a
 * u16 (the pointer's own width here), truncated in a u8.
 * expect: 0
 */
typedef unsigned char u8;
typedef unsigned short u16;

struct Header { u16 size; u8 data[4]; };
static struct Header h = { 4, { 1, 2, 3, 4 } };

int main(void)
{
	struct Header *p = &h;
	u8 *d = (u8*)((u16)p + sizeof(u16));
	u16 a = (u16)p;
	u8 lo = (u8)p;

	if(d[2] != 3)
		return 1;
	if((u8)a != lo || (struct Header*)a != p)
		return 2;
	if((short)(p + 1) - (short)p != sizeof(struct Header))
		return 3;
	return 0;
}
