/**
 * General-purpose calendar and time utilities
 *
 * These are shared by the YAML timestamp support and the ``time/time``
 * extension.  All calendar arithmetic is in the proleptic Gregorian calendar
 * and is independent of the C library's time zone handling (in particular it
 * does not depend on the non-standard `timegm`).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../util.h"


#define ASDF_SECONDS_PER_MINUTE 60
#define ASDF_SECONDS_PER_HOUR 3600
#define ASDF_SECONDS_PER_DAY 86400
#define ASDF_NANOSECONDS_PER_SECOND 1000000000


/**
 * Return true if ``year`` is a leap year in the proleptic Gregorian calendar
 */
ASDF_LOCAL bool asdf_time_is_leap_year(int64_t year);


/**
 * Return the number of days in ``month`` (1-12) of ``year``, or 0 if
 * ``month`` is out of range
 */
ASDF_LOCAL int asdf_time_days_in_month(int64_t year, int month);


/**
 * Return the number of days from 1970-01-01 to the given date
 *
 * ``month`` is 1-12 and ``day`` is 1-31; they are not range checked, and the
 * result is negative for dates before 1970.
 */
ASDF_LOCAL int64_t asdf_time_days_from_civil(int64_t year, int month, int day);


/**
 * Convert a number of days from 1970-01-01 to a year, month (1-12) and day
 * (1-31); the inverse of `asdf_time_days_from_civil`
 */
ASDF_LOCAL void asdf_time_civil_from_days(int64_t days, int64_t *year, int *month, int *day);


/**
 * Return the number of seconds from 1970-01-01T00:00:00 to the given date and
 * time, as Unix (POSIX) time; a portable equivalent of `timegm`
 *
 * As in POSIX time every day is exactly `ASDF_SECONDS_PER_DAY` seconds long:
 * leap seconds are not counted, so a leap second ``23:59:60`` is the same
 * time as ``00:00:00`` on the following day.
 *
 * No field is range checked, and out-of-range values carry over, so that e.g.
 * hour 24 is midnight of the next day.  ``month`` must be 1-12, though, since
 * it is not carried into the year.
 */
ASDF_LOCAL int64_t asdf_time_seconds_from_civil(
    int64_t year, int month, int64_t day, int64_t hour, int64_t minute, int64_t second);
