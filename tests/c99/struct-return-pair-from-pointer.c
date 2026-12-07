/* `return p->field;` of a 9-16 byte aggregate reached through a pointer
 * (ODOT/OIND/OINDEX, not a bare local): the aggregate's address and the
 * RAX:RDX result pair must not clobber each other. The first eightbyte is
 * zero in the wlmaker-shaped case (`wlmtk_window_get_size()` of a window at
 * x=0,y=0), which used to make the second load dereference address 8. */
struct box { int x, y, width, height; };
struct dd { double a, b; };
struct ld { long l; double d; };
struct dl { double d; long l; };

struct win {
	char pad[0xb20];
	struct box committed;
	struct dd dd;
	struct ld ld;
	struct dl dl;
};

static struct box get_box(struct win *w) { return w->committed; }
static struct box get_box_ind(struct box *b) { return *b; }
static struct box get_box_idx(struct box *b, int i) { return b[i]; }
static struct dd get_dd(struct win *w) { return w->dd; }
static struct ld get_ld(struct win *w) { return w->ld; }
static struct dl get_dl(struct win *w) { return w->dl; }

static struct win w;
static struct box boxes[3];

int
main(void)
{
	struct box b;
	struct dd d;
	struct ld l;
	struct dl m;

	w.committed.x = 0;
	w.committed.y = 0;
	w.committed.width = 640;
	w.committed.height = 480;
	b = get_box(&w);
	if (b.x != 0 || b.y != 0 || b.width != 640 || b.height != 480)
		return 1;

	w.committed.x = 12;
	w.committed.y = 34;
	b = get_box(&w);
	if (b.x != 12 || b.y != 34 || b.width != 640 || b.height != 480)
		return 2;

	b = get_box_ind(&w.committed);
	if (b.x != 12 || b.y != 34 || b.width != 640 || b.height != 480)
		return 3;

	boxes[2].x = 0;
	boxes[2].y = 0;
	boxes[2].width = 7;
	boxes[2].height = 9;
	b = get_box_idx(boxes, 2);
	if (b.x != 0 || b.y != 0 || b.width != 7 || b.height != 9)
		return 4;

	w.dd.a = 1.5;
	w.dd.b = 2.5;
	d = get_dd(&w);
	if (d.a != 1.5 || d.b != 2.5)
		return 5;

	w.ld.l = 0;
	w.ld.d = 3.25;
	l = get_ld(&w);
	if (l.l != 0 || l.d != 3.25)
		return 6;

	w.dl.d = 0.0;
	w.dl.l = 77;
	m = get_dl(&w);
	if (m.d != 0.0 || m.l != 77)
		return 7;
	return 0;
}
