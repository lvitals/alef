/*
 * Parameterized abstract data types (reference manual 4.8, 5.3.3).
 * `adt Stack[T]` declares a stack whose element type is the parameter
 * T; inside the adt and its methods T behaves like a polymorphic
 * typedef (see 22_poly.l), and its scope is the adt's own, so T is
 * usable outside too.
 *
 *   Stack[int] s;   the bound form: type checked as if int replaced
 *                   T, so s.push("x") would be a compile error;
 *   Stack u;        the unbound form: any value, as a polymorphic T,
 *                   taken apart again with typeof.
 *
 * Reading a T member of a bound adt narrows it to the bound type:
 * `v := s.data[i]` copies the value and leaves it in place, while
 * `v = s.data[i]` moves it out and frees the storage it occupied, so
 * that slot must not be read again until a value is stored in it.
 */
#include <alef.h>

enum { NSTACK = 8 };

adt Stack[T]
{
extern	int	tos;
extern	T	data[NSTACK];
	void	init(*Stack);
	void	push(*Stack, T);
	T	pop(*Stack);
	int	empty(*Stack);
};

void
Stack.init(Stack *s)
{
	s->tos = 0;
}

void
Stack.push(Stack *s, T v)
{
	if(s->tos == NSTACK)
		fatal("stack overflow");
	s->data[s->tos++] = v;
}

T
Stack.pop(Stack *s)
{
	if(s->tos == 0)
		fatal("stack underflow");
	return s->data[--s->tos];
}

int
Stack.empty(Stack *s)
{
	return s->tos == 0;
}

void
show(T v)
{
	typeof v {
	case int:
		print("int %d\n", v);
		break;
	case byte*:
		print("string %s\n", v);
		break;
	case float:
		print("float %g\n", v);
		break;
	default:
		print("?\n");
		break;
	}
}

void
main(void)
{
	Stack[int] s;
	Stack u;
	int i, top, moved;

	/* bound: ints in, ints out */
	s.init();
	for(i = 1; i <= 4; i++)
		s.push(i*i);
	top := s.data[s.tos-1];		/* a copy: the stack is unchanged */
	print("peek %d, depth %d\n", top, s.tos);
	moved = s.data[0];		/* moves the bottom value out */
	print("moved %d\n", moved);
	while(s.tos > 1) {		/* data[0] is gone: stop above it */
		i = s.pop();
		print("pop %d\n", i);
	}
	s.data[0] = 100;		/* refill the emptied slot with an int */
	i = s.pop();
	print("pop %d\n", i);

	/* unbound: any type, recovered with typeof */
	u.init();
	u.push((alloc T)7);
	u.push((alloc T)"seven");
	u.push((alloc T)7.5);
	while(!u.empty())
		show(u.pop());
}
