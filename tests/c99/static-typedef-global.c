/* static TypedefName g must not be exported (typesut keeps Internal). */
typedef struct G {
	int x;
	int y;
} G;

static G g = {1, 2};

int
use_g(void)
{
	return g.x + g.y;
}

int
main(void)
{
	return use_g() == 3 ? 0 : 1;
}
