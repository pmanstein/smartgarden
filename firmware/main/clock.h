#pragma once
#include <stdbool.h>
#include <time.h>
#include "sg_rtc.h"

/* Initialise the RTC, load the time from it and apply the timezone. */
void clock_init(const sg_rtc_t *rtc, const char *posix_tz);
void clock_set_tz(const char *posix_tz);
/* True once the system time came from RTC or NTP. */
bool clock_valid(void);
/* Start SNTP (call when the network is up). Repeats daily. */
void clock_start_sntp(void);
/* Force an NTP sync now; the RTC is written when it completes. */
void clock_sync_now(void);
/* Format a unix time as ISO 8601 UTC. */
void clock_iso8601(time_t t, char *buf, size_t len);
