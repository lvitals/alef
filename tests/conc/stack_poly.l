#include <alef.h>
/*
 * Polymorphic ADT Stack[T] with push/pop of a boxed int.
 */
adt Stack[T] {
	int tos;
	T data[8];
	void init(*Stack);
	void push(*Stack, T);
	T pop(*Stack);
};

void Stack.init(Stack *s) { s->tos = 0; }
void Stack.push(Stack *s, T x) { s->data[s->tos++] = x; }
T Stack.pop(Stack *s) { return s->data[--s->tos]; }

void
main(void)
{
	Stack[int] s;

	s.init();
	s.push(42);
	print("%d\n", s.pop());
}
