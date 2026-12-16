/**
 * General-purpose calendar and time utilities
 *
 * These are shared by the YAML timestamp support and the ``time/time``
 * extension.  All calendar arithmetic is in the proleptic Gregorian calendar
 * and is independent of the C library's time zone handling (in particular it
 * does not depend on the non-standard ``timegm``).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "../util.h"
#include "../value.h"


#define ASDF_SECONDS_PER_MINUTE 60
#define ASDF_SECONDS_PER_HOUR 3600
#define ASDF_SECONDS_PER_DAY 86400
#define ASDF_NANOSECONDS_PER_SECOND 1000000000
#define ASDF_MONTHS_PER_YEAR 12

/* struct tm counts years from 1900 */
#define ASDF_TM_YEAR_BASE 1900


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
 * Return the number of days in the month held in ``struct tm``; this is just
 * a shortcut for `asdf_time_days_in_month` called on a ``struct tm``.
 */
static inline int asdf_time_days_in_month_tm(const struct tm *tm) {
    return asdf_time_days_in_month(tm->tm_year + ASDF_TM_YEAR_BASE, tm->tm_mon + 1);
}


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
 * Return the number of seconds from 1970-01-01T00:00:00 to the UTC date and
 * time in ``tm``, as Unix (POSIX) time
 *
 * This is a portable equivalent of `timegm` (which is not in C11, nor on
 * Windows).
 *
 * As in POSIX time every day is exactly `ASDF_SECONDS_PER_DAY` seconds long:
 * leap seconds are not counted, so a leap second ``23:59:60`` is the same
 * time as ``00:00:00`` on the following day.
 *
 * As with `timegm`, no field is range checked, and out-of-range values carry
 * over, so that e.g. month 12 is January of the next year and hour 24 is
 * midnight of the next day.  ``tm_wday``, ``tm_yday``, and ``tm_isdst`` are
 * ignored.
 */
ASDF_LOCAL int64_t asdf_time_seconds_from_tm(const struct tm *tm);


/**
 * Return true if the text is a valid YAML 1.1 timestamp, and if so parse it
 * into ``value`` (if not ``NULL``)
 *
 * The accepted forms are those of the regular expression in
 * https://yaml.org/type/timestamp.html (as also implemented by PyYAML),
 * e.g. ``2001-12-14``, ``2001-12-14t21:59:43.10-05:00``, or
 * ``2001-12-14 21:59:43.10 -5``.  Text matching that syntax but not a real
 * date or time, e.g. ``2001-02-30``, is not a timestamp.  Fractional seconds
 * beyond nanoseconds are truncated, and a seconds value of ``60`` (a leap
 * second) is read as the first second of the next minute.
 */
ASDF_LOCAL bool asdf_time_parse_timestamp(const char *scalar, size_t len, asdf_timestamp_t *value);


/** Large enough for any output of `asdf_time_format_timestamp` */
#define ASDF_TIME_TIMESTAMP_BUFSIZE 64


/**
 * Format a timestamp as a YAML 1.1 timestamp
 *
 * See `asdf_value_of_timestamp` for the format.  Returns false if the
 * timestamp's fields are out of range, if it cannot be written as a YAML
 * timestamp (its year is not in 0 to 9999), or if ``buf`` is too small.
 */
ASDF_LOCAL bool asdf_time_format_timestamp(char *buf, size_t size, const asdf_timestamp_t *value);
