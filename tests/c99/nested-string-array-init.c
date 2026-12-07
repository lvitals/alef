/* A string initializing an array member must copy bytes into that member;
 * it must not be lowered as a pointer-valued scalar initializer. */
#include <stdint.h>
#include <string.h>

typedef struct {
	uint8_t attr;
	char on[4];
	char off[4];
} StyleAttr;

static const StyleAttr attrs[] = {
	{ 1, "4", "24" },
	{ 2, "7", "27" },
	{ 8, "1", "22" },
};

int main(void) {
	if (attrs[0].attr != 1 || attrs[1].attr != 2 || attrs[2].attr != 8)
		return 1;
	if (strcmp(attrs[1].on, "7") || strcmp(attrs[1].off, "27"))
		return 2;
	return 0;
}
