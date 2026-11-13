/****************************************************************************
 * WiiMC
 *
 * natsort.h
 * "Natural" comparison of names: numbers inside them are compared by value,
 * so "2. Song" comes before "10. Song" (strcasecmp puts "10" first)
 ***************************************************************************/

#ifndef _NATSORT_H_
#define _NATSORT_H_

#ifdef __cplusplus
extern "C" {
#endif

// like strcasecmp (<0, 0, >0), but a run of digits counts as one number:
// "track 2" < "track 10"; "02" and "2" are the same number (the shorter
// text goes first only if everything else is equal)
int strnatcasecmp(const char *a, const char *b);

#ifdef __cplusplus
}
#endif

#endif
