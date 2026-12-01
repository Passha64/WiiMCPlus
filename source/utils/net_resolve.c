/****************************************************************************
 * net_resolve.c - net_gethostbyname one call at a time, each thread with its
 * own copy of the answer
 *
 * libogc2's net_gethostbyname writes every answer into one static buffer
 * (ipBuffer, network_wii.c, "not thread safe"): IOS fills it with physical
 * addresses and the function then turns the pointers inside it into
 * addresses of the Wii, walking them. Two threads asking at once (the radio
 * connecting and its song cover asking iTunes, a logo, a list over http)
 * walked a buffer being rewritten, wrote through half-turned pointers and
 * broke the network's heap: "Exception (Program)" in mspace_memalign from
 * web_connect, the user changing radio (24/11, fix436).
 *
 * Every call of the program (http.cpp, MPlayer's tcp.c through its
 * gethostbyname macro, DLNA, FTP, libsmb2) goes through here: the Makefile
 * links net_gethostbyname to __wrap_net_gethostbyname (-Wl,--wrap). The real
 * call runs under a lock, and the answer is copied into a slot of the
 * calling thread, which keeps it until that thread asks again (as the static
 * buffer did, for one thread).
 ***************************************************************************/
#include <string.h>
#include <network.h>
#include <ogc/lwp.h>
#include <ogc/mutex.h>
#include <ogc/machine/processor.h>

struct hostent *__real_net_gethostbyname(const char *addrString);

#define SLOTS 24   // threads that may ask (the program makes about 16)
#define ADDRS 8

typedef struct
{
	lwp_t owner;               // the thread of this slot (0: free)
	struct hostent h;
	char name[256];
	char *aliases[1];          // none
	char *list[ADDRS + 1];
	char addr[ADDRS][16];
} Slot;

static Slot slots[SLOTS];
static int nextSlot = 0;       // the slot taken when every one has an owner
static mutex_t lock = LWP_MUTEX_NULL;

static Slot *SlotOf(lwp_t self)
{
	for(int i = 0; i < SLOTS; i++)
		if(slots[i].owner == self)
			return &slots[i];
	for(int i = 0; i < SLOTS; i++)
		if(slots[i].owner == 0)
			return &slots[i];
	Slot *s = &slots[nextSlot]; // more threads than slots: the oldest one
	nextSlot = (nextSlot + 1) % SLOTS;
	return s;
}

struct hostent *__wrap_net_gethostbyname(const char *addrString)
{
	if(lock == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(lock == LWP_MUTEX_NULL)
			LWP_MutexInit(&lock, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(lock);
	struct hostent *real = __real_net_gethostbyname(addrString);
	struct hostent *out = NULL;
	if(real)
	{
		Slot *s = SlotOf(LWP_GetSelf());
		s->owner = LWP_GetSelf();
		int len = real->h_length > 16 ? 16 : real->h_length;
		strncpy(s->name, real->h_name ? real->h_name : "", sizeof(s->name) - 1);
		s->name[sizeof(s->name) - 1] = 0;
		s->aliases[0] = NULL;
		int n = 0;
		for(; real->h_addr_list && real->h_addr_list[n] && n < ADDRS; n++)
		{
			memcpy(s->addr[n], real->h_addr_list[n], len);
			s->list[n] = s->addr[n];
		}
		s->list[n] = NULL;
		s->h.h_name = s->name;
		s->h.h_aliases = s->aliases;
		s->h.h_addrtype = real->h_addrtype;
		s->h.h_length = len;
		s->h.h_addr_list = s->list;
		out = &s->h;
	}
	LWP_MutexUnlock(lock);
	return out;
}
