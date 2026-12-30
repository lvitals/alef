/* Structure members through pointers: a binary tree, built and searched. */
#include <stdio.h>

typedef struct Node Node;
struct Node {
	int key;
	int count;
	Node *left;
	Node *right;
};

enum { N = 60000 };

static Node pool[N];
static int npool;

static Node *
find(Node **root, int key)
{
	Node *n;

	while((n = *root) != 0) {
		if(key == n->key)
			return n;
		root = key < n->key ? &n->left : &n->right;
	}
	n = &pool[npool++];
	n->key = key;
	*root = n;
	return n;
}

int
main(void)
{
	Node *root;
	unsigned x;
	long s;
	int i, pass;

	root = 0;
	for(pass = 0; pass < 12; pass++) {
		x = 12345;
		for(i = 0; i < N; i++) {
			x = x * 1103515245 + 12345;
			find(&root, (int)((x >> 8) & 0xffff))->count += pass;
		}
	}
	s = 0;
	for(i = 0; i < npool; i++)
		s += (long)pool[i].key * pool[i].count;
	printf("%d %ld\n", npool, s);
	return 0;
}
