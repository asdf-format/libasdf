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
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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


bool asdf_time_tm_from_seconds(int64_t seconds, struct tm *out) {
    int64_t days = asdf_floor_div(seconds, ASDF_SECONDS_PER_DAY);
    int64_t seconds_of_day = asdf_floor_mod(seconds, ASDF_SECONDS_PER_DAY);
    int64_t year = 0;
    int month = 0;
    int day = 0;

    asdf_time_civil_from_days(days, &year, &month, &day);

    if (year - ASDF_TM_YEAR_BASE > INT_MAX || year - ASDF_TM_YEAR_BASE < INT_MIN)
        return false;

    memset(out, 0, sizeof(*out));
    out->tm_year = (int)(year - ASDF_TM_YEAR_BASE);
    out->tm_mon = month - 1;
    out->tm_mday = day;
    out->tm_hour = (int)(seconds_of_day / ASDF_SECONDS_PER_HOUR);
    out->tm_min = (int)((seconds_of_day % ASDF_SECONDS_PER_HOUR) / ASDF_SECONDS_PER_MINUTE);
    out->tm_sec = (int)(seconds_of_day % ASDF_SECONDS_PER_MINUTE);
    /* 1970-01-01 was a Thursday */
    out->tm_wday = (int)asdf_floor_mod(days + 4, 7);
    out->tm_yday = (int)(days - asdf_time_days_from_civil(year, 1, 1));
    return true;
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

/*
 * Julian Dates
 */

#define JD_B1900 2415020.31352
#define JD_MJD 2400000.5
#define JD_J2000 2451545.0

/* Calendar constants */
#define JD_GREGORIAN_START 2299161.0
#define JD_CORRECTION_REF 1867216.25
#define JD_CALENDAR_OFFSET 122.1
#define JD_BASE_YEAR 4716
#define JD_YEAR_LENGTH 365.25
#define GREGORIAN_OFFSET 1524.0
#define AVG_MONTH_LENGTH 30.6001
#define AVG_YEAR_LENGTH 365.242198781
#define DAYS_IN_CENTURY 36524.2198781


/* Julian Date to Gregorian calendar conversion */
void asdf_time_jd_to_tm(const double jd, struct tm *t, time_t *nanoseconds) {
    const double jd_shift = jd + 0.5;
    const int jd_int = (int)jd_shift;
    const double day_fraction = jd_shift - jd_int;

    int jd_adjust;
    if (jd_int < JD_GREGORIAN_START) {
        jd_adjust = jd_int;
    } else {
        const int leap_adjust = (int)((jd_int - JD_CORRECTION_REF) / DAYS_IN_CENTURY);
        jd_adjust = jd_int + 1 + leap_adjust - (leap_adjust / 4);
    }

    const int calendar_day = jd_adjust + (int)GREGORIAN_OFFSET;
    const int year_base = (int)((calendar_day - JD_CALENDAR_OFFSET) / JD_YEAR_LENGTH);
    const int days_in_years = (int)(JD_YEAR_LENGTH * year_base);
    const int month_base = (int)((calendar_day - days_in_years) / AVG_MONTH_LENGTH);

    const int day = calendar_day - days_in_years - (int)(AVG_MONTH_LENGTH * month_base) +
                    day_fraction;
    const int month = month_base < 14 ? month_base - 1 : month_base - 13;
    const int year = month > 2 ? year_base - JD_BASE_YEAR : year_base - JD_BASE_YEAR - 1;

    const double total_seconds = (day_fraction * ASDF_SECONDS_PER_DAY) + 0.5;
    const int hour = (int)(total_seconds / ASDF_SECONDS_PER_HOUR);
    const int minute = (int)((total_seconds - hour * ASDF_SECONDS_PER_HOUR) /
                             ASDF_SECONDS_PER_MINUTE);
    const double seconds_whole = total_seconds - hour * ASDF_SECONDS_PER_HOUR -
                                 minute * ASDF_SECONDS_PER_MINUTE;
    const int second = (int)seconds_whole;
    const double fractional_seconds = seconds_whole - second;

    t->tm_year = year - 1900;
    t->tm_mon = month - 1;
    t->tm_mday = day;
    t->tm_hour = hour;
    t->tm_min = minute;
    t->tm_sec = second;

    if (nanoseconds) {
        *nanoseconds = (time_t)(fractional_seconds * 1e9) + 0.5;
    }
}


void asdf_time_mjd_to_tm(const double mjd, struct tm *t, time_t *nsec) {
    const double jd = mjd + JD_MJD;
    asdf_time_jd_to_tm(jd, t, nsec);
}


double asdf_time_byear_to_jd(const double b) {
    return JD_B1900 + AVG_YEAR_LENGTH * (b - 1900.0);
}


/* Julian epoch (jyear) to Julian Date: J2000.0 == JD 2451545.0, one Julian year
 * is exactly 365.25 days. */
double asdf_time_jyear_to_jd(const double j) {
    return JD_J2000 + JD_YEAR_LENGTH * (j - 2000.0);
}


/*
 * Date and time parsing
 *
 * `asdf_time_parse_iso` parses ISO 8601-like dates and times, as used both by
 * YAML 1.1 timestamps and by the string formats of ``time/time`` (``iso``,
 * ``isot``, ``fits``, etc.).  These are close enough to share one parser, and
 * their differences are selected by `asdf_time_iso_flag_t` flags.
 *
 * The YAML 1.1 timestamp syntax (https://yaml.org/type/timestamp.html) is
 * either a date alone:
 *
 *     [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]
 *
 * or a date and time, with optional fractional seconds and time zone:
 *
 *     [0-9][0-9][0-9][0-9]-[0-9][0-9]?-[0-9][0-9]?
 *     ([Tt]|[ \t]+)[0-9][0-9]?:[0-9][0-9]:[0-9][0-9]
 *     (\.[0-9]*)?
 *     (([ \t]*)Z|[-+][0-9][0-9]?(:[0-9][0-9])?)?
 *
 * As in PyYAML, whitespace is also allowed before a numeric UTC offset (the
 * spec's own example "2001-12-14 21:59:43.10 -5" has it).
 *
 * Note that the syntax alone does not capture whether the value is a valid
 * date and time; that requires further calendar math (see
 * ``time_fields_valid``).
 */

#define TIME_YEAR_DIGITS 4
#define TIME_LONG_YEAR_DIGITS 5
#define TIME_YDAY_DIGITS 3
#define TIME_FRACTION_DIGITS 9
#define TIMESTAMP_MAX_YEAR 9999
#define TIMESTAMP_MAX_LONG_YEAR 99999
#define TIMESTAMP_MAX_UTC_OFFSET ASDF_SECONDS_PER_DAY


/* The year: YYYY, or with ASDF_TIME_ISO_LONG_YEAR also [+-]YYYYY */
static bool parse_time_year(
    const char **ptr, const char *end, unsigned int opts, asdf_time_fields_t *fields) {
    const char *cur = *ptr;
    int sign = 1;
    int year = 0;

    if ((opts & ASDF_TIME_ISO_LONG_YEAR) && cur < end && (*cur == '+' || *cur == '-')) {
        sign = (*cur == '-') ? -1 : 1;
        cur++;

        if (!asdf_scan_uint(&cur, end, TIME_LONG_YEAR_DIGITS, TIME_LONG_YEAR_DIGITS, &year))
            return false;
    } else if (!asdf_scan_uint(&cur, end, TIME_YEAR_DIGITS, TIME_YEAR_DIGITS, &year)) {
        return false;
    }

    fields->tm.tm_year = (sign * year) - ASDF_TM_YEAR_BASE;
    *ptr = cur;
    return true;
}


void asdf_time_scan_fraction(const char **ptr, const char *end, int32_t *nanoseconds) {
    const char *cur = *ptr;
    const char *digits = NULL;
    int nsec = 0;

    if (!asdf_scan_char(&cur, end, '.'))
        return;

    digits = cur;
    asdf_scan_uint(&cur, end, 0, TIME_FRACTION_DIGITS, &nsec);

    for (size_t ndigits = cur - digits; ndigits < TIME_FRACTION_DIGITS; ndigits++)
        nsec *= 10;

    /* Skip any digits past the ninth */
    asdf_scan_uint(&cur, end, 0, SIZE_MAX, NULL);
    *ptr = cur;
    *nanoseconds = nsec;
}


/* The date/time separator: T or t, and/or one or more spaces or tabs */
static bool parse_time_separator(const char **ptr, const char *end, unsigned int opts) {
    const char *cur = *ptr;

    if ((opts & ASDF_TIME_ISO_SEP_T) &&
        (asdf_scan_char(&cur, end, 'T') || asdf_scan_char(&cur, end, 't'))) {
        *ptr = cur;
        return true;
    }

    if (opts & ASDF_TIME_ISO_SEP_BLANK) {
        cur = asdf_skip_blank(cur, end);

        if (cur != *ptr) {
            *ptr = cur;
            return true;
        }
    }

    return false;
}


/* The time of day: [H]H:MM[:SS[.fff]] */
static bool parse_time_of_day(
    const char **ptr, const char *end, unsigned int opts, asdf_time_fields_t *fields) {
    const char *cur = *ptr;
    size_t min_hour_digits = (opts & ASDF_TIME_ISO_SHORT_FIELDS) ? 1 : 2;

    if (!asdf_scan_uint(&cur, end, min_hour_digits, 2, &fields->tm.tm_hour) ||
        !asdf_scan_char(&cur, end, ':') || !asdf_scan_uint(&cur, end, 2, 2, &fields->tm.tm_min))
        return false;

    if (asdf_scan_char(&cur, end, ':')) {
        if (!asdf_scan_uint(&cur, end, 2, 2, &fields->tm.tm_sec))
            return false;

        asdf_time_scan_fraction(&cur, end, &fields->nanoseconds);
    } else if (!(opts & ASDF_TIME_ISO_NO_SECONDS)) {
        return false;
    }

    *ptr = cur;
    return true;
}


/* The optional time zone: Z or a +/- offset of [H]H or [H]H:MM */
static bool parse_time_zone(
    const char **ptr, const char *end, unsigned int opts, asdf_time_fields_t *fields) {
    const char *cur = asdf_skip_blank(*ptr, end);
    int sign = 1;
    int hours = 0;
    int minutes = 0;

    if (!(opts & ASDF_TIME_ISO_TZ) || cur == end) {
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

    int seconds = (hours * ASDF_SECONDS_PER_HOUR) + (minutes * ASDF_SECONDS_PER_MINUTE);
    fields->utc_offset = sign * seconds;
    *ptr = cur;
    return true;
}


/* All time fields are non-negative as parsed; a second of 60 is a leap second */
static bool time_of_day_valid(const struct tm *tm) {
    return tm->tm_hour <= 23 && tm->tm_min <= 59 && tm->tm_sec <= 60;
}


static bool time_fields_valid(const asdf_time_fields_t *fields) {
    const struct tm *tm = &fields->tm;

    /* tm_mon is -1 for a month of 00 */
    return (tm->tm_mon >= 0 && tm->tm_mon < ASDF_MONTHS_PER_YEAR) &&
           (tm->tm_mday >= 1 && tm->tm_mday <= asdf_time_days_in_month_tm(tm)) &&
           time_of_day_valid(tm);
}


bool asdf_time_parse_iso(const char *str, size_t len, unsigned int opts, asdf_time_fields_t *out) {
    const char *ptr = str;
    const char *end = str + len;
    const char *field = NULL;
    size_t min_digits = (opts & ASDF_TIME_ISO_SHORT_FIELDS) ? 1 : 2;
    bool two_digit_date = true;
    asdf_time_fields_t fields = {0};

    if (!str || !parse_time_year(&ptr, end, opts, &fields) || !asdf_scan_char(&ptr, end, '-'))
        return false;

    field = ptr;

    if (!asdf_scan_uint(&ptr, end, min_digits, 2, &fields.tm.tm_mon))
        return false;

    two_digit_date = (ptr - field == 2);

    if (!asdf_scan_char(&ptr, end, '-'))
        return false;

    field = ptr;

    if (!asdf_scan_uint(&ptr, end, min_digits, 2, &fields.tm.tm_mday))
        return false;

    two_digit_date = two_digit_date && (ptr - field == 2);
    fields.tm.tm_mon -= 1;

    if (ptr == end) {
        /* The date-only form always requires two-digit months and days */
        if (!(opts & ASDF_TIME_ISO_DATE_ONLY) || !two_digit_date)
            return false;

        fields.flags = ASDF_TIMESTAMP_DATE_ONLY;
    } else if (
        !parse_time_separator(&ptr, end, opts) || !parse_time_of_day(&ptr, end, opts, &fields) ||
        !parse_time_zone(&ptr, end, opts, &fields) || ptr != end) {
        return false;
    }

    if (!time_fields_valid(&fields))
        return false;

    if (out)
        *out = fields;

    return true;
}


bool asdf_time_parse_yday(const char *str, size_t len, asdf_time_fields_t *out) {
    const char *ptr = str;
    const char *end = str + len;
    int year = 0;
    asdf_time_fields_t fields = {0};

    if (!str || !asdf_scan_uint(&ptr, end, TIME_YEAR_DIGITS, TIME_YEAR_DIGITS, &year) ||
        !asdf_scan_char(&ptr, end, ':') ||
        !asdf_scan_uint(&ptr, end, TIME_YDAY_DIGITS, TIME_YDAY_DIGITS, &fields.tm.tm_mday))
        return false;

    /* The day of the year is a day of January that carries over into the
     * following months */
    fields.tm.tm_year = year - ASDF_TM_YEAR_BASE;
    fields.flags = ASDF_TIMESTAMP_NO_TZ;

    if (ptr == end) {
        fields.flags |= ASDF_TIMESTAMP_DATE_ONLY;
    } else if (
        !asdf_scan_char(&ptr, end, ':') ||
        !parse_time_of_day(&ptr, end, ASDF_TIME_ISO_NO_SECONDS, &fields) || ptr != end) {
        return false;
    }

    if (fields.tm.tm_mday < 1 || fields.tm.tm_mday > (asdf_time_is_leap_year(year) ? 366 : 365) ||
        !time_of_day_valid(&fields.tm))
        return false;

    if (out)
        *out = fields;

    return true;
}


int64_t asdf_time_fields_seconds(const asdf_time_fields_t *fields) {
    return asdf_time_seconds_from_tm(&fields->tm) - fields->utc_offset;
}


bool asdf_time_parse_timestamp(const char *scalar, size_t len, asdf_timestamp_t *value) {
    asdf_time_fields_t fields = {0};

    if (!asdf_time_parse_iso(scalar, len, ASDF_TIME_ISO_YAML, &fields))
        return false;

    if (value) {
        value->seconds = asdf_time_fields_seconds(&fields);
        value->nanoseconds = fields.nanoseconds;
        value->utc_offset = fields.utc_offset;
        value->flags = fields.flags;
    }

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
static void format_time_fraction(char *buf, size_t size, int32_t nanoseconds) {
    size_t len = 0;

    buf[0] = '\0';

    if (nanoseconds == 0)
        return;

    snprintf(buf, size, ".%09" PRId32, nanoseconds);
    len = strlen(buf);

    while (len > 1 && buf[len - 1] == '0')
        buf[--len] = '\0';
}


/* The time zone: nothing, Z, or a UTC offset +HH:MM */
static void format_time_zone(char *buf, size_t size, const asdf_time_fields_t *fields) {
    char sign = fields->utc_offset < 0 ? '-' : '+';
    uint32_t offset = 0;

    if (fields->utc_offset == 0) {
        snprintf(buf, size, "Z");
        return;
    }

    /* The offset is already known to be less than a day; the modulus just
     * tells the compiler that each field fits in two digits */
    offset = fields->utc_offset < 0 ? -(uint32_t)fields->utc_offset : (uint32_t)fields->utc_offset;
    snprintf(
        buf,
        size,
        "%c%02u:%02u",
        sign,
        (unsigned int)((offset / ASDF_SECONDS_PER_HOUR) % 24),
        (unsigned int)((offset / ASDF_SECONDS_PER_MINUTE) % 60));
}


bool asdf_time_format_iso(
    char *buf, size_t size, const asdf_time_fields_t *fields, unsigned int opts) {
    /* Sized for any int, although the year is checked first */
    char year_str[sizeof("-2147483648")];
    char fraction[TIME_FRACTION_DIGITS + 2] = "";
    char tz[sizeof("+HH:MM")] = "";
    char sep = '\0';
    bool write_tz = false;
    int year = 0;
    int len = 0;

    if (!buf || !fields || !time_fields_valid(fields) || fields->nanoseconds < 0 ||
        fields->nanoseconds >= ASDF_NANOSECONDS_PER_SECOND ||
        fields->utc_offset <= -TIMESTAMP_MAX_UTC_OFFSET ||
        fields->utc_offset >= TIMESTAMP_MAX_UTC_OFFSET ||
        fields->utc_offset % ASDF_SECONDS_PER_MINUTE != 0)
        return false;

    write_tz = (opts & ASDF_TIME_ISO_TZ) && !(fields->flags & ASDF_TIMESTAMP_NO_TZ);

    /* Without a time zone the time could only be read back as UTC */
    if (!write_tz && fields->utc_offset != 0)
        return false;

    if (opts & ASDF_TIME_ISO_SEP_T)
        sep = 'T';
    else if (opts & ASDF_TIME_ISO_SEP_BLANK)
        sep = ' ';
    else
        return false;

    /* Compare before adding the base, which could overflow */
    if (fields->tm.tm_year > TIMESTAMP_MAX_LONG_YEAR - ASDF_TM_YEAR_BASE ||
        fields->tm.tm_year < -TIMESTAMP_MAX_LONG_YEAR - ASDF_TM_YEAR_BASE)
        return false;

    year = fields->tm.tm_year + ASDF_TM_YEAR_BASE;

    if (year >= 0 && year <= TIMESTAMP_MAX_YEAR)
        snprintf(year_str, sizeof(year_str), "%04d", year);
    else if (opts & ASDF_TIME_ISO_LONG_YEAR)
        snprintf(year_str, sizeof(year_str), "%c%05d", year < 0 ? '-' : '+', abs(year));
    else
        return false;

    if ((opts & ASDF_TIME_ISO_DATE_ONLY) && (fields->flags & ASDF_TIMESTAMP_DATE_ONLY)) {
        len = snprintf(
            buf, size, "%s-%02d-%02d", year_str, fields->tm.tm_mon + 1, fields->tm.tm_mday);
        return len > 0 && (size_t)len < size;
    }

    format_time_fraction(fraction, sizeof(fraction), fields->nanoseconds);

    if (write_tz)
        format_time_zone(tz, sizeof(tz), fields);

    len = snprintf(
        buf,
        size,
        "%s-%02d-%02d%c%02d:%02d:%02d%s%s",
        year_str,
        fields->tm.tm_mon + 1,
        fields->tm.tm_mday,
        sep,
        fields->tm.tm_hour,
        fields->tm.tm_min,
        fields->tm.tm_sec,
        fraction,
        tz);

    return len > 0 && (size_t)len < size;
}


bool asdf_time_format_timestamp(char *buf, size_t size, const asdf_timestamp_t *value) {
    asdf_time_fields_t fields = {0};

    if (!buf || !value || !timestamp_value_valid(value))
        return false;

    /* The date and time are written as the local time at the UTC offset */
    if (!asdf_time_tm_from_seconds(value->seconds + value->utc_offset, &fields.tm))
        return false;

    fields.nanoseconds = value->nanoseconds;
    fields.utc_offset = value->utc_offset;
    fields.flags = value->flags;

    return asdf_time_format_iso(
        buf, size, &fields, ASDF_TIME_ISO_DATE_ONLY | ASDF_TIME_ISO_SEP_T | ASDF_TIME_ISO_TZ);
}


// NOLINTEND(readability-magic-numbers)
