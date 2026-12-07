/*
 * Between chan.c and alt.c only (not part of alefrt.h): how an alt
 * that found no case ready waits for one of its channels to change.
 *
 * The alt owns one AltWait and hangs an AltLink on each of its
 * channels (alef_altwatch). Every state change of a channel - made
 * under its mutex - wakes the AltWaits linked to that channel alone:
 * `fired` is set under the AltWait's own mutex and its condvar
 * signalled. Lock order: channel, then AltWait; an alt never takes a
 * channel's mutex while holding its AltWait's.
 */
#include <pthread.h>

typedef struct AltWait AltWait;
struct AltWait
{
	pthread_mutex_t	m;
	pthread_cond_t	cv;
	int		fired;
	void		*task;	/* non-nil: a parked task to wake instead */
};

typedef struct AltLink AltLink;
struct AltLink
{
	AltWait	*w;
	AltLink	*next;
};

void	alef_altwatch(AlefChan *c, AltLink *l, int on);
int	alef_trysend(AlefChan *c, void *valptr, int size, int sig);
int	alef_tryrecv(AlefChan *c, void *dst, int size, int sig);
void	alef_chantype(AlefChan *c, int sig, int size);
void	alef_altrecv(AlefChan *c, int delta);

/* task.c: park the running task until woken (see its header) */
int	alef_taskactive(void);
int	alef_taskyield(void);
void*	alef_taskself(void);
void	alef_taskwake(void *task);
void	alef_taskpark(void);
