/*
 * The allocator's block header (heap.c, alloc2.c).
 */
/* an object's size: unsigned and as wide as int, which is what the
 * compiler passes malloc on these targets */
typedef unsigned int size_t;

typedef struct Block Block;
struct Block
{
	size_t	size;		/* bytes, this header included */
	Block	*next;		/* the free list, by address */
};

enum { Align = 2 * sizeof(void*) };

void	*malloc(size_t);
void	free(void*);
void	__alef_csenter(void);	/* the runtime's critical section (rt.h) */
void	__alef_csleave(void);
