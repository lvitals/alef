/*
 * Alef-specific: threads in a dynamic executable whose DT_NEEDED host
 * libraries (libtcl.so -> glibc) own %fs.
 *
 * __init_tp() keeps the host TCB instead of installing Alef's (see its
 * note), so an Alef struct pthread cannot be reached through %fs. Here:
 *
 *  - every thread's Alef struct pthread is found by its host TCB
 *    pointer (%fs:0) in a small table; the main thread is __alef_tp;
 *  - threads the host created itself (Tcl_CreateThread) are adopted on
 *    their first __pthread_self() and retired by a host TSD destructor;
 *  - pthread_create() delegates to the HOST pthread_create (the new
 *    thread must be a real host thread: it may run host code, e.g. a
 *    Tcl interpreter), wrapping the start routine so the Alef side is
 *    registered before any Alef code runs in it.
 *
 * Host functions are found at run time through ld.so's _r_debug link
 * map (AT_BASE), since Alef's own dlsym() only knows the static image.
 */
#define _GNU_SOURCE
#include <elf.h>
#include <string.h>
#include "pthread_impl.h"
#include "stdio_impl.h"
#include "libc.h"
#include "lock.h"


struct hlink {
	uintptr_t l_addr;
	char *l_name;
	Elf64_Dyn *l_ld;
	struct hlink *l_next, *l_prev;
};

struct hdebug {
	int r_version;
	struct hlink *r_map;
};

static uintptr_t dynptr(uintptr_t v, uintptr_t base)
{
	/* glibc relocates DSO dynamic sections in place; ld.so's own and
	 * the vDSO's may still hold link-time values. */
	return v < base ? v + base : v;
}

static uint32_t gnuhash(const char *s)
{
	uint32_t h = 5381;
	for (; *s; s++) h = h*33 + (unsigned char)*s;
	return h;
}

static uint32_t sysvhash(const char *s)
{
	uint32_t h = 0, g;
	for (; *s; s++) {
		h = (h<<4) + (unsigned char)*s;
		g = h & 0xf0000000;
		if (g) h ^= g>>24;
		h &= ~g;
	}
	return h;
}

static int symok(const Elf64_Sym *sym, const uint16_t *versym, size_t i,
	const char *strtab, const char *name)
{
	if (!sym[i].st_value || sym[i].st_shndx == SHN_UNDEF) return 0;
	if (versym && (versym[i] & 0x8000)) return 0;	/* hidden version */
	return !strcmp(strtab + sym[i].st_name, name);
}

static void *dsosym(uintptr_t base, Elf64_Dyn *dyn, const char *name)
{
	const Elf64_Sym *sym = 0;
	const char *strtab = 0;
	const uint32_t *gh = 0, *sh = 0;
	const uint16_t *versym = 0;
	size_t i;

	for (; dyn->d_tag != DT_NULL; dyn++) {
		switch (dyn->d_tag) {
		case DT_SYMTAB: sym = (void *)dynptr(dyn->d_un.d_ptr, base); break;
		case DT_STRTAB: strtab = (void *)dynptr(dyn->d_un.d_ptr, base); break;
		case DT_HASH: sh = (void *)dynptr(dyn->d_un.d_ptr, base); break;
		case DT_GNU_HASH: gh = (void *)dynptr(dyn->d_un.d_ptr, base); break;
		case DT_VERSYM: versym = (void *)dynptr(dyn->d_un.d_ptr, base); break;
		}
	}
	if (!sym || !strtab) return 0;

	if (gh) {
		uint32_t nb = gh[0], off = gh[1], nbloom = gh[2];
		const uint32_t *buckets = (const uint32_t *)
			((const uint64_t *)(gh + 4) + nbloom);
		const uint32_t *chain = buckets + nb;
		uint32_t h = gnuhash(name), h2;

		if (!nb) return 0;
		i = buckets[h % nb];
		if (!i) return 0;
		for (;; i++) {
			h2 = chain[i - off];
			if ((h|1) == (h2|1) && symok(sym, versym, i, strtab, name))
				return (void *)(base + sym[i].st_value);
			if (h2 & 1) break;
		}
		return 0;
	}
	if (sh) {
		uint32_t nb = sh[0];
		const uint32_t *bucket = sh + 2, *chain = bucket + nb;

		for (i = bucket[sysvhash(name) % nb]; i; i = chain[i])
			if (symok(sym, versym, i, strtab, name))
				return (void *)(base + sym[i].st_value);
	}
	return 0;
}

static struct hlink *hostmap(void)
{
	static struct hdebug *rd;
	uintptr_t base = 0;
	size_t i;

	if (!rd) {
		const Elf64_Ehdr *eh;
		const Elf64_Phdr *ph;

		for (i = 0; libc.auxv && libc.auxv[i]; i += 2)
			if (libc.auxv[i] == AT_BASE) base = libc.auxv[i+1];
		if (!base) return 0;
		eh = (void *)base;
		ph = (void *)(base + eh->e_phoff);
		for (i = 0; i < eh->e_phnum; i++)
			if (ph[i].p_type == PT_DYNAMIC) {
				rd = dsosym(base, (void *)(base + ph[i].p_vaddr),
					"_r_debug");
				break;
			}
		if (!rd) return 0;
	}
	return rd->r_map;
}

/* First definition of `name` in a host DSO (never the Alef image). */
static void *hostsym(const char *name)
{
	struct hlink *l;
	void *p;

	l = hostmap();
	if (!l) return 0;
	for (l = l->l_next; l; l = l->l_next)	/* skip the executable */
		if ((p = dsosym(l->l_addr, l->l_ld, name)))
			return p;
	return 0;
}

static struct {
	int (*create)(unsigned long *, const void *, void *(*)(void *), void *);
	int (*attr_init)(void *);
	int (*attr_destroy)(void *);
	int (*attr_setdetachstate)(void *, int);
	int (*attr_setstacksize)(void *, size_t);
	_Noreturn void (*exit)(void *);
	int (*key_create)(unsigned *, void (*)(void *));
	int (*setspecific)(unsigned, const void *);
} host;
static volatile int host_state;	/* 0 unresolved, 1 ok, -1 missing */

/* LOCK() is a no-op while libc.need_locks is 0, which is exactly the
 * window in which the first threads register: spin instead. */
static void spin_lock(volatile int *l)
{
	while (a_cas(l, 0, 1)) a_spin();
}

static void spin_unlock(volatile int *l)
{
	a_store(l, 0);
}
static unsigned host_key;

static void retire(pthread_t self, int current);

static void foreign_dtor(void *p)
{
	pthread_t self = p;

	while (self->cancelbuf) {
		void (*f)(void *) = self->cancelbuf->__f;
		void *x = self->cancelbuf->__x;
		self->cancelbuf = self->cancelbuf->__next;
		f(x);
	}
	__pthread_tsd_run_dtors();
	retire(self, 1);
}

static int host_init(void)
{
	static volatile int lock;

	if (host_state) return host_state > 0;
	spin_lock(&lock);
	if (!host_state) {
		host.create = hostsym("pthread_create");
		host.attr_init = hostsym("pthread_attr_init");
		host.attr_destroy = hostsym("pthread_attr_destroy");
		host.attr_setdetachstate = hostsym("pthread_attr_setdetachstate");
		host.attr_setstacksize = hostsym("pthread_attr_setstacksize");
		host.exit = hostsym("pthread_exit");
		host.key_create = hostsym("pthread_key_create");
		host.setspecific = hostsym("pthread_setspecific");
		if (host.create && host.attr_init && host.attr_destroy &&
		    host.attr_setdetachstate && host.attr_setstacksize &&
		    host.exit && host.key_create && host.setspecific &&
		    !host.key_create(&host_key, foreign_dtor))
			host_state = 1;
		else
			host_state = -1;
	}
	spin_unlock(&lock);
	return host_state > 0;
}

/* --- %fs -> struct pthread ------------------------------------------- */

#define NSLOT 4096
static struct slot {
	volatile uintptr_t tp;
	pthread_t td;
} slots[NSLOT];
static volatile int slot_lock;

static int slot_add(uintptr_t tp, pthread_t td)
{
	int i;

	spin_lock(&slot_lock);
	for (i = 0; i < NSLOT; i++)
		if (!slots[i].tp) {
			slots[i].td = td;
			a_barrier();
			slots[i].tp = tp;
			break;
		}
	spin_unlock(&slot_lock);
	return i < NSLOT ? 0 : -1;
}

static void slot_del(uintptr_t tp)
{
	int i;

	if (!tp) return;
	for (i = 0; i < NSLOT; i++)
		if (slots[i].tp == tp) {
			slots[i].tp = 0;
			a_barrier();
			break;
		}
}

static pthread_t td_alloc(void)
{
	size_t size = (sizeof(struct pthread) + __pthread_tsd_size + PAGE_SIZE-1)
		& -PAGE_SIZE;
	unsigned char *map;
	pthread_t td;

	/* raw syscall: errno would recurse into __pthread_self() */
	map = (void *)__syscall(SYS_mmap, 0, size, PROT_READ|PROT_WRITE,
		MAP_PRIVATE|MAP_ANON, -1, 0);
	if ((uintptr_t)map > -4096UL) return 0;
	td = (void *)map;
	td->self = td;
	td->map_base = map;
	td->map_size = size;
	td->tsd = (void *)(map + sizeof(struct pthread));
	td->locale = &libc.global_locale;
	td->robust_list.head = &td->robust_list.head;
	td->canary = __alef_tp->canary;
	td->sysinfo = __alef_tp->sysinfo;
	td->next = td->prev = td;
	return td;
}

/* Link a new thread into the Alef thread list (needs locks from now). */
static void enlist(pthread_t self, pthread_t td)
{
	__tl_lock();
	if (!libc.threads_minus_1++) libc.need_locks = 1;
	td->next = self->next;
	td->prev = self;
	td->next->prev = td;
	td->prev->next = td;
	__tl_unlock();
}

/* Undo enlist() and free or hand td to its joiner. Returns with td
 * possibly unmapped: callers must not touch it afterwards. `current`:
 * td is the calling thread (not a create() that never started). */
static void retire(pthread_t self, int current)
{
	uintptr_t tp = self->host_tp;
	int state = a_cas(&self->detach_state, DT_JOINABLE, DT_EXITING);

	LOCK(self->killlock);
	__tl_lock();
	self->tid = 0;
	UNLOCK(self->killlock);
	if (current) __do_orphaned_stdio_locks();
	if (!--libc.threads_minus_1) libc.need_locks = -1;
	self->next->prev = self->prev;
	self->prev->next = self->next;
	self->prev = self->next = self;
	slot_del(tp);
	if (state == DT_DETACHED) {
		__syscall(SYS_munmap, self->map_base, self->map_size);
	} else {
		a_store(&self->detach_state, DT_EXITED);
		__wake(&self->detach_state, 1, 1);
	}
	__tl_unlock();
}

static pthread_t adopt(uintptr_t tp)
{
	pthread_t td;

	if (!host_init() || !(td = td_alloc()))
		a_crash();
	td->detach_state = DT_DETACHED;
	td->tid = __syscall(SYS_gettid);
	td->host_tp = tp;
	if (slot_add(tp, td)) a_crash();
	__alef_threaded_init(__alef_tp);
	enlist(__alef_tp, td);
	host.setspecific(host_key, td);
	return td;
}

pthread_t __alef_host_self(void)
{
	uintptr_t tp = __get_tp();
	int i;

	if (tp == __alef_host_main_tp) return __alef_tp;
	for (i = 0; i < NSLOT; i++)
		if (slots[i].tp == tp) return slots[i].td;
	return adopt(tp);
}

/* --- create / exit ---------------------------------------------------- */

struct hstart {
	void *(*entry)(void *);
	void *arg;
	pthread_t td;
	int c11;
	volatile int ready;
};

static void *hstart(void *p)
{
	struct hstart *hs = p;
	void *(*entry)(void *) = hs->entry;
	void *arg = hs->arg;
	int c11 = hs->c11;
	pthread_t td = hs->td;

	td->tid = __syscall(SYS_gettid);
	td->host_tp = __get_tp();
	slot_add(td->host_tp, td);
	a_store(&hs->ready, 1);
	__wake(&hs->ready, 1, 1);	/* hs is on the creator's stack: done */

	if (c11)
		__pthread_exit((void *)(uintptr_t)((int (*)(void *))entry)(arg));
	__pthread_exit(entry(arg));
	return 0;
}

int __alef_host_pthread_create(pthread_t *res, const pthread_attr_t *attrp,
	void *(*entry)(void *), void *arg)
{
	int c11 = (attrp == __ATTRP_C11_THREAD), ret;
	union { char b[64]; long double align; } hattr;
	unsigned long htid;
	struct hstart hs;
	pthread_t self, td;

	if (!host_init()) return ENOSYS;
	self = __pthread_self();
	if (!(td = td_alloc())) return EAGAIN;
	td->detach_state = (attrp && !c11 && attrp->_a_detach) ?
		DT_DETACHED : DT_JOINABLE;
	__alef_threaded_init(self);
	enlist(self, td);

	hs.entry = entry;
	hs.arg = arg;
	hs.td = td;
	hs.c11 = c11;
	hs.ready = 0;

	/* The host thread is always detached: joining is Alef's business. */
	host.attr_init(&hattr);
	host.attr_setdetachstate(&hattr, 1 /* host PTHREAD_CREATE_DETACHED */);
	if (attrp && !c11 && attrp->_a_stacksize)
		host.attr_setstacksize(&hattr, attrp->_a_stacksize);
	ret = host.create(&htid, &hattr, hstart, &hs);
	host.attr_destroy(&hattr);
	if (ret) {
		/* never ran: take it back out of the list */
		td->detach_state = DT_DETACHED;
		retire(td, 0);
		return EAGAIN;
	}
	while (!hs.ready)
		__wait(&hs.ready, 0, 0, 1);
	*res = td;
	return 0;
}

_Noreturn void __alef_host_pthread_exit(pthread_t self, int unused)
{
	(void)unused;
	if (!host_init()) a_crash();
	if (self == __alef_tp)		/* main thread: nothing Alef to free */
		host.exit(self->result);
	retire(self, 1);
	host.exit(0);
}
