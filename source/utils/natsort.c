/****************************************************************************
 * WiiMC
 *
 * natsort.c
 * "Natural" comparison of names (see natsort.h)
 ***************************************************************************/

#include <ctype.h>
#include <string.h>

#include "natsort.h"

static int is_digit(unsigned char c)
{
	return c >= '0' && c <= '9';
}

// compares the two numbers that start at *pa and *pb and moves both pointers
// past them: by value, without converting (a long run of digits can't
// overflow), so leading zeros are skipped and then the longer run is bigger
static int compare_numbers(const unsigned char **pa, const unsigned char **pb)
{
	const unsigned char *a = *pa, *b = *pb;
	const unsigned char *sa, *sb;
	int la, lb, i;

	while(*a == '0') a++;
	while(*b == '0') b++;
	sa = a; sb = b;
	while(is_digit(*a)) a++;
	while(is_digit(*b)) b++;
	la = a - sa;
	lb = b - sb;
	*pa = a;
	*pb = b;

	if(la != lb)
		return la < lb ? -1 : 1;
	for(i = 0; i < la; i++)
		if(sa[i] != sb[i])
			return sa[i] < sb[i] ? -1 : 1;
	return 0;
}

int strnatcasecmp(const char *a, const char *b)
{
	const unsigned char *pa = (const unsigned char *)a;
	const unsigned char *pb = (const unsigned char *)b;

	while(*pa && *pb)
	{
		if(is_digit(*pa) && is_digit(*pb))
		{
			int c = compare_numbers(&pa, &pb);
			if(c != 0)
				return c;
			continue;
		}

		// other characters as strcasecmp does (UTF-8 bytes compare as they are)
		int ca = tolower(*pa), cb = tolower(*pb);
		if(ca != cb)
			return ca < cb ? -1 : 1;
		pa++;
		pb++;
	}
	if(*pa || *pb)
		return *pa ? 1 : -1;

	// equal as numbers ("02" and "2"): keep a stable order
	return strcasecmp(a, b);
}
