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
 ***************************************************************************/
#include <stddef.h>

void *mspace_memalign(void *msp, size_t alignment, size_t bytes);

void *wiimc_net_mspace_malloc(void *msp, size_t bytes)
{
	return mspace_memalign(msp, 32, (bytes + 31) & ~(size_t)31);
}
