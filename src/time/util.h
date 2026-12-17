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
 * Convert Unix (POSIX) time to UTC calendar fields; the inverse of
 * `asdf_time_seconds_from_tm`
 *
 * This is a portable and thread-safe equivalent of `gmtime_r`, but for a
 * 64-bit time regardless of the size of ``time_t``.  All fields of ``out``
 * are set, including ``tm_wday`` and ``tm_yday``, and ``tm_isdst`` is 0.
 * Returns false if the year does not fit in ``tm_year``.
 */
ASDF_LOCAL bool asdf_time_tm_from_seconds(int64_t seconds, struct tm *out);


/**
 * Split a number of seconds into whole seconds (rounded down) and
 * nanoseconds (rounded to nearest)
 *
 * Returns false if the seconds are not finite or overflow ``int64_t``.
 */
ASDF_LOCAL bool asdf_time_split_seconds(
    double frac_seconds, int64_t *seconds, int32_t *nanoseconds);


/**
 * Convert a (fractional) number of days since the Unix epoch to Unix time
 *
 * For example, for a Julian Date ``jd`` the days are ``jd - 2440587.5``.
 * Returns false if the days are not finite or the seconds overflow
 * ``int64_t``.
 */
ASDF_LOCAL bool asdf_time_days_to_seconds(double days, int64_t *seconds, int32_t *nanoseconds);


/**
 * Convert a Besselian epoch (e.g. 1950.0 for B1950) to days since the Unix
 * epoch, for `asdf_time_days_to_seconds`
 *
 * B1900.0 is JD 2415020.31352, and one Besselian year is 365.242198781 days.
 */
ASDF_LOCAL double asdf_time_byear_to_days(double byear);


/**
 * Convert a Julian epoch (e.g. 2000.0 for J2000) to days since the Unix
 * epoch, for `asdf_time_days_to_seconds`
 *
 * J2000.0 is JD 2451545.0, and one Julian year is exactly 365.25 days.
 */
ASDF_LOCAL double asdf_time_jyear_to_days(double jyear);


/**
 * Flags selecting variations on the ISO 8601-like date and time syntax, as
 * read by `asdf_time_parse_iso` and written by `asdf_time_format_iso`
 *
 * When parsing, the flags say which variations are accepted.  Without any
 * flags only ``YYYY-MM-DD[T ]HH:MM:SS[.fff]`` is accepted, and that only with
 * at least one separator flag.
 *
 * When formatting, the flags say which variations may be written; see
 * `asdf_time_format_iso` for how each one is used.
 *
 * This should not be confused with `asdf_timestamp_flag_t`; it has overlap
 * with it, but that only describes the form of one YAML timestamp, whereas
 * these flags cover a wider range of variations allowed by the different
 * time/time formats.
 */
typedef enum {
    /** Allow a date alone, ``YYYY-MM-DD`` (always with two-digit fields) */
    ASDF_TIME_ISO_DATE_ONLY = 1U << 0,
    /** Allow ``T`` or ``t`` between the date and the time */
    ASDF_TIME_ISO_SEP_T = 1U << 1,
    /** Allow one or more spaces or tabs between the date and the time */
    ASDF_TIME_ISO_SEP_BLANK = 1U << 2,
    /** Allow one-digit months, days, and hours (when there is a time) */
    ASDF_TIME_ISO_SHORT_FIELDS = 1U << 3,
    /** Allow a time without seconds, ``HH:MM`` */
    ASDF_TIME_ISO_NO_SECONDS = 1U << 4,
    /**
     * Allow a time zone after the time: ``Z``, or a UTC offset ``+HH``,
     * ``+HH:MM`` (one-digit hours allowed), optionally preceded by blanks
     */
    ASDF_TIME_ISO_TZ = 1U << 5,
    /** Also allow a signed five-digit year ``[+-]YYYYY``, as in FITS */
    ASDF_TIME_ISO_LONG_YEAR = 1U << 6,
} asdf_time_iso_flag_t;


/** The YAML 1.1 timestamp syntax (see `asdf_time_parse_timestamp`) */
#define ASDF_TIME_ISO_YAML \
    (ASDF_TIME_ISO_DATE_ONLY | ASDF_TIME_ISO_SEP_T | ASDF_TIME_ISO_SEP_BLANK | \
     ASDF_TIME_ISO_SHORT_FIELDS | ASDF_TIME_ISO_TZ)


/**
 * A date and time as written, plus what ``struct tm`` has no portable fields
 * for
 *
 * As always with ``struct tm``, ``tm_year`` counts from 1900 and ``tm_mon``
 * from 0.  Only the date and time fields of ``tm`` are set by the parsers;
 * use `asdf_time_fields_seconds` to get the instant they represent.
 */
typedef struct {
    struct tm tm;
    /** Fractional seconds, in nanoseconds */
    int32_t nanoseconds;
    /** The UTC offset, in seconds east of UTC (0 if no time zone given) */
    int32_t utc_offset;
    /** `asdf_timestamp_flag_t` flags describing the form of the input */
    uint32_t flags;
} asdf_time_fields_t;


/**
 * Parse an ISO 8601-like date and time, with the variations allowed by
 * ``opts`` (a combination of `asdf_time_iso_flag_t`), into ``out`` (if not
 * ``NULL``)
 *
 * Returns false if the text does not match the syntax in full, or is not a
 * real date and time, e.g. ``2001-02-30``.  Fractional seconds beyond
 * nanoseconds are truncated, and a seconds value of ``60`` (a leap second) is
 * allowed.
 */
ASDF_LOCAL bool asdf_time_parse_iso(
    const char *str, size_t len, unsigned int opts, asdf_time_fields_t *out);


/**
 * Parse a year and day-of-year date and time ``YYYY:DDD[:HH:MM[:SS[.fff]]]``
 * into ``out`` (if not ``NULL``)
 *
 * The day of the year is stored as a day of January (``tm_mon`` 0, and
 * ``tm_mday`` 1 to 366), which `asdf_time_fields_seconds` carries over into
 * the right month.
 */
ASDF_LOCAL bool asdf_time_parse_yday(const char *str, size_t len, asdf_time_fields_t *out);


/**
 * Scan optional fractional seconds ``.fff`` at ``*ptr``, into ``nanoseconds``
 *
 * If there is no ``.`` nothing is scanned and ``nanoseconds`` is unchanged.
 * The digits may be empty, as in ``12:00:00.``, and digits beyond nanoseconds
 * are truncated.
 */
ASDF_LOCAL void asdf_time_scan_fraction(const char **ptr, const char *end, int32_t *nanoseconds);


/** Return the UTC instant of parsed fields, in Unix (POSIX) time */
ASDF_LOCAL int64_t asdf_time_fields_seconds(const asdf_time_fields_t *fields);


/**
 * Return true if the text is a valid YAML 1.1 timestamp, and if so parse it
 * into ``value`` (if not ``NULL``)
 *
 * The accepted forms are those of the regular expression in
 * https://yaml.org/type/timestamp.html (as also implemented by PyYAML),
 * e.g. ``2001-12-14``, ``2001-12-14t21:59:43.10-05:00``, or
 * ``2001-12-14 21:59:43.10 -5``; that is `asdf_time_parse_iso` with
 * `ASDF_TIME_ISO_YAML`.  A seconds value of ``60`` (a leap second) is read
 * as the first second of the next minute.
 */
ASDF_LOCAL bool asdf_time_parse_timestamp(const char *scalar, size_t len, asdf_timestamp_t *value);


/**
 * Format a date and time in the ISO 8601-like syntax
 *
 * This is the inverse of `asdf_time_parse_iso`: ``fields->tm`` gives the
 * date and time as written (only its date and time-of-day fields are used),
 * at the UTC offset ``fields->utc_offset``.  The fractional seconds are
 * written in the fewest digits needed, and not at all if zero.
 *
 * ``opts`` (a combination of `asdf_time_iso_flag_t`) say which variations
 * may be written:
 *
 * - `ASDF_TIME_ISO_DATE_ONLY`: write only the date if ``fields->flags`` has
 *   `ASDF_TIMESTAMP_DATE_ONLY`
 * - `ASDF_TIME_ISO_SEP_T` / `ASDF_TIME_ISO_SEP_BLANK`: separate the date and
 *   time with ``T``, or else with a space; one of them is required
 * - `ASDF_TIME_ISO_TZ`: write the time zone (``Z`` or ``+HH:MM``), unless
 *   ``fields->flags`` has `ASDF_TIMESTAMP_NO_TZ`
 * - `ASDF_TIME_ISO_LONG_YEAR`: write a year outside 0 to 9999 as
 *   ``[+-]YYYYY``
 *
 * The other flags are accepted but have no effect: fields are always written
 * in full.
 *
 * Returns false if the fields are out of range, if they cannot be written
 * with the given ``opts`` (including a nonzero UTC offset without a time zone,
 * which would be read back as UTC), or if ``buf`` is too small.
 */
ASDF_LOCAL bool asdf_time_format_iso(
    char *buf, size_t size, const asdf_time_fields_t *fields, unsigned int opts);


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
