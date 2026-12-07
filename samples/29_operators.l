/*
 * Expression operators beyond the arithmetic ones the other samples
 * lean on: bitwise ~ & | ^, shifts << >> (a right shift of an unsigned
 * operand fills with zeroes), logical ! && ||, unary + and -, and
 * every compound assignment `x op= y` (x is evaluated once).
 *
 * `continue N` resumes the Nth enclosing loop, as `break N` leaves the
 * Nth enclosing compound (see 23_resource_server.l's `break 2`).
 *
 * Assignment promotion (reference manual 5.23.1) also applies to
 * function arguments: an aggr passed where one of its unnamed member
 * types is expected hands over that member.
 */
#include <alef.h>

aggr Point {
	int	x;
	int	y;
};

aggr Pixel {
	Point;			/* unnamed: a Pixel promotes to its Point */
	int	colour;
};

int
manhattan(Point p)
{
	return p.x + p.y;
}

void
main(void)
{
	int a, b, i, j;
	uint u;
	Pixel px;

	a = 0x5A;			/* 0101 1010 */
	b = 0x0F;			/* 0000 1111 */
	print("a&b=%x a|b=%x a^b=%x ~a&0xFF=%x\n", a&b, a|b, a^b, ~a&0xFF);
	print("a<<2=%d a>>3=%d\n", a<<2, a>>3);
	u = 0x80000000;
	print("u>>31=%d -8>>1=%d\n", (int)(u>>31), -8>>1);
	print("!a=%d !0=%d a&&b=%d a&&0=%d 0||b=%d\n", !a, !0, a&&b, a&&0, 0||b);
	print("+a=%d -a=%d\n", +a, -a);

	a = 7;
	a += 3;		print("+= %d\n", a);
	a -= 2;		print("-= %d\n", a);
	a *= 5;		print("*= %d\n", a);
	a /= 3;		print("/= %d\n", a);
	a %= 5;		print("%%= %d\n", a);
	a <<= 4;	print("<<= %d\n", a);
	a >>= 1;	print(">>= %d\n", a);
	a |= 0x3;	print("|= %d\n", a);
	a &= 0x1C;	print("&= %d\n", a);
	a ^= 0xFF;	print("^= %d\n", a);

	/* continue 2: skip the rest of the inner loop and the outer body */
	for(i = 0; i < 4; i++) {
		for(j = 0; j < 4; j++) {
			if(j > i)
				continue 2;
			print("%d%d ", i, j);
		}
		print("| ");		/* only reached when the inner loop ends */
	}
	print("\n");

	px.x = 3;
	px.y = 4;
	px.colour = 0xFF0000;
	print("manhattan(px) = %d\n", manhattan(px));
}
