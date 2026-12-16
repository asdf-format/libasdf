/**
 * General-purpose calendar and time utilities, including parsing/formatting
 *
 * The civil <-> days conversions are Howard Hinnant's public domain
 * algorithms (https://howardhinnant.github.io/date_algorithms.html), which
 * work for any date in the proleptic Gregorian calendar representable in the
 * integer types used.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "util.h"


/* Days in a 400 year Gregorian era */
#define DAYS_PER_ERA 146097
#define YEARS_PER_ERA 400
/* Days from 0000-03-01 (the start of era 0 in the algorithm) to 1970-01-01 */
#define EPOCH_DAYS_OFFSET 719468


// Almost everything in this file is magic numbers
// NOLINTBEGIN(readability-magic-numbers)


bool asdf_time_is_leap_year(int64_t year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}


int asdf_time_days_in_month(int64_t year, int month) {
    static const int days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    if (month < 1 || month > 12)
        return 0;

    if (month == 2 && asdf_time_is_leap_year(year))
        return 29;

    return days_in_month[month - 1];
}


/* See https://howardhinnant.github.io/date_algorithms.html#days_from_civil */
int64_t asdf_time_days_from_civil(int64_t year, int month, int day) {
    /* Treat the year as starting on March 1 so that leap days fall at the end */
    year -= (month <= 2);
    int64_t era = asdf_floor_div(year, YEARS_PER_ERA);
    int64_t yoe = year - (era * YEARS_PER_ERA);
    int64_t doy = (((153 * (month > 2 ? month - 3 : month + 9)) + 2) / 5) + day - 1;
    int64_t doe = (yoe * 365) + (yoe / 4) - (yoe / 100) + doy;
    return (era * DAYS_PER_ERA) + doe - EPOCH_DAYS_OFFSET;
}


int64_t asdf_time_seconds_from_tm(const struct tm *tm) {
    /* Carry the month into the year; days_from_civil is linear in the day,
     * so the remaining fields carry over just by adding them up */
    int64_t year = (int64_t)tm->tm_year + ASDF_TM_YEAR_BASE +
                   asdf_floor_div(tm->tm_mon, ASDF_MONTHS_PER_YEAR);
    int month = (int)asdf_floor_mod(tm->tm_mon, ASDF_MONTHS_PER_YEAR) + 1;
    int64_t days = asdf_time_days_from_civil(year, month, 1) + tm->tm_mday - 1;

    return (days * ASDF_SECONDS_PER_DAY) + ((int64_t)tm->tm_hour * ASDF_SECONDS_PER_HOUR) +
           ((int64_t)tm->tm_min * ASDF_SECONDS_PER_MINUTE) + tm->tm_sec;
}


/* See https://howardhinnant.github.io/date_algorithms.html#civil_from_days */
void asdf_time_civil_from_days(int64_t days, int64_t *year, int *month, int *day) {
    days += EPOCH_DAYS_OFFSET;
    int64_t era = asdf_floor_div(days, DAYS_PER_ERA);
    int64_t doe = days - (era * DAYS_PER_ERA);
    int64_t yoe = (doe - (doe / 1460) + (doe / 36524) - (doe / (DAYS_PER_ERA - 1))) / 365;
    int64_t doy = doe - ((365 * yoe) + (yoe / 4) - (yoe / 100));
    int64_t mp = ((5 * doy) + 2) / 153;
    int mon = (int)(mp < 10 ? mp + 3 : mp - 9);

    *year = yoe + (era * YEARS_PER_ERA) + (mon <= 2);
    *month = mon;
    *day = (int)(doy - (((153 * mp) + 2) / 5) + 1);
}

/** YAML 1.1 timestamps
 *
 * The syntax, from https://yaml.org/type/timestamp.html, is either a date
 * alone:
 *
 *     [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]
 *
 * or a date and time, with optional fractional seconds and time zone::
 *
 *     [0-9][0-9][0-9][0-9]-[0-9][0-9]?-[0-9][0-9]?
 *     ([Tt]|[ \t]+)[0-9][0-9]?:[0-9][0-9]:[0-9][0-9]
 *     (\.[0-9]*)?
 *     (([ \t]*)Z|[-+][0-9][0-9]?(:[0-9][0-9])?)?
 *
 * As in PyYAML, whitespace is also allowed before a numeric UTC offset (the
 * spec's own example "2001-12-14 21:59:43.10 -5" has it).
 *
 * Note that this regexp alone does not capture whether the value is a valid
 * timestamp; just the rough shape of it for pattern matching--the actual
 * validity of the timestamp requires further calendar math; see e.g.
 * ``timestamp_fields_valid``.
 */

/* Length of the date-only form YYYY-MM-DD */
#define TIMESTAMP_DATE_ONLY_LEN 10
#define TIMESTAMP_YEAR_DIGITS 4
#define TIMESTAMP_FRACTION_DIGITS 9
#define TIMESTAMP_MAX_YEAR 9999
#define TIMESTAMP_MAX_UTC_OFFSET ASDF_SECONDS_PER_DAY


/* Intermediate representation used during timestamp parsing: the date and
 * time as written, plus additional fields for what ``struct tm`` does not
 * support, including the ``asdf_timestamp_t`` flags.  This is later converted
 * to an asdf_timestamp_t, which represents the time simply as seconds (in
 * Unix time) and nanoseconds (plus offset).
 */
typedef struct {
    struct tm tm;
    int32_t nanoseconds;
    int32_t utc_offset;
    uint32_t flags;
} timestamp_fields_t;


/* Fractional seconds; digits beyond nanoseconds are truncated */
static void parse_timestamp_fraction(const char **ptr, const char *end, int32_t *nanoseconds) {
    const char *cur = *ptr;
    const char *digits = NULL;
    int nsec = 0;

    if (!asdf_scan_char(&cur, end, '.'))
        return;

    digits = cur;
    asdf_scan_uint(&cur, end, 0, TIMESTAMP_FRACTION_DIGITS, &nsec);

    for (size_t ndigits = cur - digits; ndigits < TIMESTAMP_FRACTION_DIGITS; ndigits++)
        nsec *= 10;

    /* Skip any digits past the ninth */
    asdf_scan_uint(&cur, end, 0, SIZE_MAX, NULL);
    *ptr = cur;
    *nanoseconds = nsec;
}


/* The time of day, from the date/time separator through fractional seconds */
static bool parse_timestamp_time(const char **ptr, const char *end, timestamp_fields_t *fields) {
    const char *cur = asdf_skip_blank(*ptr, end);

    /* The date/time separator is T, t, or one or more spaces or tabs */
    if (cur == *ptr && !asdf_scan_char(&cur, end, 'T') && !asdf_scan_char(&cur, end, 't'))
        return false;

    if (!asdf_scan_uint(&cur, end, 1, 2, &fields->tm.tm_hour) || !asdf_scan_char(&cur, end, ':') ||
        !asdf_scan_uint(&cur, end, 2, 2, &fields->tm.tm_min) || !asdf_scan_char(&cur, end, ':') ||
        !asdf_scan_uint(&cur, end, 2, 2, &fields->tm.tm_sec))
        return false;

    parse_timestamp_fraction(&cur, end, &fields->nanoseconds);
    *ptr = cur;
    return true;
}


/* The optional time zone: Z or a +/- offset of [H]H or [H]H:MM */
static bool parse_timestamp_tz(const char **ptr, const char *end, timestamp_fields_t *fields) {
    const char *cur = asdf_skip_blank(*ptr, end);
    int sign = 1;
    int hours = 0;
    int minutes = 0;

    if (cur == end) {
        /* No time zone, but trailing whitespace is not allowed either */
        if (cur != *ptr)
            return false;

        fields->flags |= ASDF_TIMESTAMP_NO_TZ;
        return true;
    }

    if (*cur == 'Z') {
        *ptr = cur + 1;
        return true;
    }

    if (*cur != '+' && *cur != '-')
        return false;

    sign = (*cur == '-') ? -1 : 1;
    cur++;

    if (!asdf_scan_uint(&cur, end, 1, 2, &hours))
        return false;

    if (asdf_scan_char(&cur, end, ':') && !asdf_scan_uint(&cur, end, 2, 2, &minutes))
        return false;

    if (hours > 23 || minutes > 59)
        return false;

    fields->utc_offset = sign *
                         ((hours * ASDF_SECONDS_PER_HOUR) + (minutes * ASDF_SECONDS_PER_MINUTE));
    *ptr = cur;
    return true;
}


static bool timestamp_fields_valid(const timestamp_fields_t *fields) {
    const struct tm *tm = &fields->tm;

    /* All fields are non-negative as parsed, except tm_mon which is -1 for a
     * month of 00; a second of 60 is a leap second */
    return (tm->tm_mon >= 0 && tm->tm_mon < ASDF_MONTHS_PER_YEAR) &&
           (tm->tm_mday >= 1 && tm->tm_mday <= asdf_time_days_in_month_tm(tm)) &&
           (tm->tm_hour <= 23 && tm->tm_min <= 59 && tm->tm_sec <= 60);
}


bool asdf_time_parse_timestamp(const char *scalar, size_t len, asdf_timestamp_t *value) {
    const char *ptr = scalar;
    const char *end = scalar + len;
    timestamp_fields_t fields = {0};

    if (!scalar || len < TIMESTAMP_DATE_ONLY_LEN)
        return false;

    if (!asdf_scan_uint(
            &ptr, end, TIMESTAMP_YEAR_DIGITS, TIMESTAMP_YEAR_DIGITS, &fields.tm.tm_year) ||
        !asdf_scan_char(&ptr, end, '-') || !asdf_scan_uint(&ptr, end, 1, 2, &fields.tm.tm_mon) ||
        !asdf_scan_char(&ptr, end, '-') || !asdf_scan_uint(&ptr, end, 1, 2, &fields.tm.tm_mday))
        return false;

    fields.tm.tm_year -= ASDF_TM_YEAR_BASE;
    fields.tm.tm_mon -= 1;

    if (ptr == end) {
        /* The date-only form requires two-digit months and days */
        if (len != TIMESTAMP_DATE_ONLY_LEN)
            return false;

        fields.flags = ASDF_TIMESTAMP_DATE_ONLY;
    } else if (
        !parse_timestamp_time(&ptr, end, &fields) || !parse_timestamp_tz(&ptr, end, &fields) ||
        ptr != end) {
        return false;
    }

    if (!timestamp_fields_valid(&fields))
        return false;

    if (!value)
        return true;

    value->seconds = asdf_time_seconds_from_tm(&fields.tm) - fields.utc_offset;
    value->nanoseconds = fields.nanoseconds;
    value->utc_offset = fields.utc_offset;
    value->flags = fields.flags;
    return true;
}


static bool timestamp_value_valid(const asdf_timestamp_t *value) {
    return value->nanoseconds >= 0 && value->nanoseconds < ASDF_NANOSECONDS_PER_SECOND &&
           value->utc_offset > -TIMESTAMP_MAX_UTC_OFFSET &&
           value->utc_offset < TIMESTAMP_MAX_UTC_OFFSET &&
           value->utc_offset % ASDF_SECONDS_PER_MINUTE == 0 &&
           value->seconds > INT64_MIN + TIMESTAMP_MAX_UTC_OFFSET &&
           value->seconds < INT64_MAX - TIMESTAMP_MAX_UTC_OFFSET;
}


/* Fractional seconds in the fewest digits, or nothing if zero */
static void format_timestamp_fraction(char *buf, size_t size, int32_t nanoseconds) {
    size_t len = 0;

    buf[0] = '\0';

    if (nanoseconds == 0)
        return;

    snprintf(buf, size, ".%09" PRId32, nanoseconds);
    len = strlen(buf);

    while (len > 1 && buf[len - 1] == '0')
        buf[--len] = '\0';
}


static void format_timestamp_tz(char *buf, size_t size, const asdf_timestamp_t *value) {
    char sign = value->utc_offset < 0 ? '-' : '+';
    uint32_t offset = 0;

    if (value->flags & ASDF_TIMESTAMP_NO_TZ) {
        buf[0] = '\0';
        return;
    }

    if (value->utc_offset == 0) {
        snprintf(buf, size, "Z");
        return;
    }

    /* The offset is already known to be less than a day; the modulus just
     * tells the compiler that each field fits in two digits */
    offset = value->utc_offset < 0 ? -(uint32_t)value->utc_offset : (uint32_t)value->utc_offset;
    snprintf(
        buf,
        size,
        "%c%02u:%02u",
        sign,
        (unsigned int)((offset / ASDF_SECONDS_PER_HOUR) % 24),
        (unsigned int)((offset / ASDF_SECONDS_PER_MINUTE) % 60));
}


bool asdf_time_format_timestamp(char *buf, size_t size, const asdf_timestamp_t *value) {
    char fraction[TIMESTAMP_FRACTION_DIGITS + 2];
    char tz[sizeof("+HH:MM")];
    int64_t local = 0;
    int64_t seconds_of_day = 0;
    int64_t year = 0;
    int month = 0;
    int day = 0;
    int len = 0;

    if (!buf || !value || !timestamp_value_valid(value))
        return false;

    /* The date and time are written as the local time at the UTC offset */
    local = value->seconds + value->utc_offset;
    seconds_of_day = asdf_floor_mod(local, ASDF_SECONDS_PER_DAY);
    asdf_time_civil_from_days(asdf_floor_div(local, ASDF_SECONDS_PER_DAY), &year, &month, &day);

    if (year < 0 || year > TIMESTAMP_MAX_YEAR)
        return false;

    if (value->flags & ASDF_TIMESTAMP_DATE_ONLY) {
        len = snprintf(buf, size, "%04d-%02d-%02d", (int)year, month, day);
    } else {
        format_timestamp_fraction(fraction, sizeof(fraction), value->nanoseconds);
        format_timestamp_tz(tz, sizeof(tz), value);
        len = snprintf(
            buf,
            size,
            "%04d-%02d-%02dT%02d:%02d:%02d%s%s",
            (int)year,
            month,
            day,
            (int)(seconds_of_day / ASDF_SECONDS_PER_HOUR),
            (int)((seconds_of_day % ASDF_SECONDS_PER_HOUR) / ASDF_SECONDS_PER_MINUTE),
            (int)(seconds_of_day % ASDF_SECONDS_PER_MINUTE),
            fraction,
            tz);
    }

    return len > 0 && (size_t)len < size;
}

// NOLINTEND(readability-magic-numbers)
