#ifndef TIME_H_
#define TIME_H_

#include <stdbool.h>
#include <stdint.h>

// A 1 millisecond duration expressed in units of 100 nanoseconds.
// This is useful for calls to `SetTimer`
#define DURATION_1MS 10000

/**
 * Return the delta time in milliseconds. If `overwrite` is true, then also set
 * the value of `since` to the current time.
 */
double get_delta(uint64_t *since, bool overwrite);

/**
 * Sleep for the given duration in milliseconds.
 */
void sleep(uint64_t duration);

/**
 * Prepare the TSC by measuring the approximate number of cycles in a second
 */
void calibrate_tsc();

uint64_t ticks_now();

#endif // TIME_H_
