/*
 * `adt` declares an abstract data type - like a C++ class: data
 * members plus methods operating on them. Unlike aggr/union, its
 * default visibility is inverted: data is private to the type's own
 * methods unless marked `extern`, while methods are visible globally
 * unless marked `intern`. A method's name is `Typename.method`; if
 * its first parameter is written `*Typename` (asterisk before the
 * type, not after), the compiler supplies that pointer automatically
 * at each call site (`v.push(1)`, not `Vec.push(&v, 1)`).
 */
#include <alef.h>

enum { NMAX = 8 };

adt Vec {
	int	n;
	int	data[NMAX];

	void	init(*Vec);
	void	push(*Vec, int);
	int	pop(*Vec);
	int	empty(*Vec);
intern	void	grow(*Vec);		/* only callable from Vec's own methods */
};

void
Vec.init(Vec *v)
{
	v->n = 0;			/* n is private: only a Vec method may touch it */
}

void
Vec.grow(Vec *v)
{
	(void)v;	/* real growth needs alloc/realloc - out of scope for this sample */
}

void
Vec.push(Vec *v, int x)
{
	if(v->n == NMAX)
		v->grow();		/* intern: only callable from another Vec method */
	v->data[v->n++] = x;
}

int
Vec.pop(Vec *v)
{
	return v->data[--v->n];
}

int
Vec.empty(Vec *v)
{
	return v->n == 0;
}

void
main(void)
{
	Vec v;

	v.init();
	v.push(1);
	v.push(2);
	v.push(3);
	while(!v.empty())
		print("%d ", v.pop());
	print("\n");
}
