struct Edge {
	float x;
};

int
main(void)
{
	struct Edge edge, *p;
	int offset;

	edge.x = 5.5f;
	p = &edge;
	offset = 2;
	p->x -= offset;
	p->x /= offset;
	return edge.x == 1.75f ? 0 : 1;
}
