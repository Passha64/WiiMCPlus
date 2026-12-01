/****************************************************************************
 * net_heap_align.c - keeps libogc2's network buffers on whole cache lines
 *
 * libogc2's network_wii.c takes every buffer it hands to IOS (the data of
 * net_send/net_recv, the poll list, the DNS name) from a small mspace with
 * mspace_malloc, which only aligns to 8 bytes. When IOS answers, the IPC code
 * invalidates the data cache over the buffer, rounded out to 32-byte lines:
 * the bytes that share the first and last line with the buffer are thrown
 * away too. Those bytes are dlmalloc chunk headers of the same heap. If
 * another thread allocated or freed in the net heap while the call was
 * blocked (the stream cache thread sits in net_recv for seconds while the
 * menu opens a playlist over http), its header changes are lost and the next
 * net_free traps in mspace_free: the "Exception (Program)" seen in
 * net_sendto -> net_free.
 *
 * The Makefile copies network_wii.o out of libogc.a with its mspace_malloc
 * calls renamed to the function below, which returns 32-byte aligned blocks
 * that fill whole cache lines, so no header ever shares a line with a buffer.
 *
 * Its mspace_free is renamed too: network_wii.c takes no lock around the net
 * heap, and two threads on the network at once (the radio's TLS handshake
 * and a logo or cover download) changed it together: "Exception (Program)"
 * in mspace_memalign from net_recvfrom, starting a radio (21/11, fix423).
 * The two calls below run one at a time (interrupts off: a few microseconds,
 * and no thread can switch in the middle).
 ***************************************************************************/
#include <stddef.h>
#include <ogc/machine/processor.h>

void *mspace_memalign(void *msp, size_t alignment, size_t bytes);
void mspace_free(void *msp, void *mem);

void *wiimc_net_mspace_malloc(void *msp, size_t bytes)
{
	unsigned int level;
	_CPU_ISR_Disable(level);
	void *p = mspace_memalign(msp, 32, (bytes + 31) & ~(size_t)31);
	_CPU_ISR_Restore(level);
	return p;
}

void wiimc_net_mspace_free(void *msp, void *mem)
{
	unsigned int level;
	_CPU_ISR_Disable(level);
	mspace_free(msp, mem);
	_CPU_ISR_Restore(level);
}
