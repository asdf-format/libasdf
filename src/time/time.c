#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "stc/cregex.h"

#include "./time.h"

#include "../error.h"
#include "../extension_registry.h"
#include "../log.h"
#include "../util.h"
#include "../value.h"
#include "../yaml.h"

/**
 * Auto-detect patterns -- compiled once upon first use
 *
 * Each pattern uses capture groups for all date/time fields so that
 * out-of-range values can be flagged.  Patterns deliberately avoid
 * digit-range sub-expressions (e.g. ``[0-5][0-9]`` for minutes) because STC
 * cregex has a hard limit of ``CREG_MAX_CLASSES`` (16) character-class slots
 * per compiled pattern.  Range validation is done manually after the match.
 *
 * Capture group layout per pattern index:
 *   TIME_AUTO_IDX_ISO:
 *     [1]=year [2]=month [3]=day
 *     [4]=optional "T/space + time" [5]=hour [6]=minute [7]=second [8]=frac
 *   TIME_AUTO_IDX_BYEAR:
 *     [1]=integer-part [2]=optional fractional
 *   TIME_AUTO_IDX_JYEAR:
 *     [1]=integer-part [2]=optional fractional
 *   TIME_AUTO_IDX_YDAY:
 *     [1]=year [2]=day-of-year [3]=hour [4]=minute [5]=second [6]=optional frac
 *   TIME_AUTO_IDX_FITS:
 *     same layout as ISO, but [1]=year additionally permits the FITS "long"
 *     form: an explicit sign followed by exactly five digits (e.g. +02025).
 */
enum {
    TIME_AUTO_IDX_ISO = 0,
    TIME_AUTO_IDX_BYEAR,
    TIME_AUTO_IDX_JYEAR,
    TIME_AUTO_IDX_YDAY,
    TIME_AUTO_IDX_FITS,
    TIME_AUTO_COUNT,
};

static const struct {
    asdf_time_format_t type;
    const char *pattern;
} time_auto_patterns[TIME_AUTO_COUNT] = {
    [TIME_AUTO_IDX_ISO] =
        {
            ASDF_TIME_FORMAT_ISO,
            "^(\\d\\d\\d\\d)-(\\d\\d)-(\\d\\d)([T ](\\d\\d):(\\d\\d):(\\d\\d)(.\\d+)?)?",
        },
    [TIME_AUTO_IDX_BYEAR] =
        {
            ASDF_TIME_FORMAT_BYEAR,
            "^B(\\d+)(.\\d+)?",
        },
    [TIME_AUTO_IDX_JYEAR] =
        {
            ASDF_TIME_FORMAT_JYEAR,
            "^J(\\d+)(.\\d+)?",
        },
    [TIME_AUTO_IDX_YDAY] =
        {
            ASDF_TIME_FORMAT_YDAY,
            "^(\\d\\d\\d\\d):(\\d\\d\\d):(\\d\\d):(\\d\\d):(\\d\\d)(.\\d+)?",
        },
    /* Like ISO, but the year alternately allows the FITS "long" form: an
     * explicit sign plus exactly five digits, for years outside 0-9999.  The
     * plain four-digit branch means an ordinary FITS value validates too;
     * because ISO is matched first during auto-detection, a value is only
     * guessed as FITS when the signed long-year form is present. */
    [TIME_AUTO_IDX_FITS] =
        {
            ASDF_TIME_FORMAT_FITS,
            "^([+-]\\d\\d\\d\\d\\d|\\d\\d\\d\\d)-(\\d\\d)-(\\d\\d)([T "
            "](\\d\\d):(\\d\\d):(\\d\\d)(.\\d+)?)?",
        },
};


static cregex time_auto_regexes[TIME_AUTO_COUNT];
static atomic_bool time_auto_regexes_compiled = false;


static void compile_time_auto_regexes(void) {
    if (atomic_load_explicit(&time_auto_regexes_compiled, memory_order_acquire))
        return;
    for (size_t jdx = 0; jdx < TIME_AUTO_COUNT; jdx++)
        time_auto_regexes[jdx] = cregex_make(time_auto_patterns[jdx].pattern, CREG_DEFAULT);
    atomic_store_explicit(&time_auto_regexes_compiled, true, memory_order_release);
}


ASDF_DESTRUCTOR static void drop_time_auto_regexes(void) {
    if (atomic_load_explicit(&time_auto_regexes_compiled, memory_order_acquire)) {
        for (size_t jdx = 0; jdx < TIME_AUTO_COUNT; jdx++) {
            if (time_auto_regexes[jdx].prog)
                cregex_drop(&time_auto_regexes[jdx]);
        }
        atomic_store_explicit(&time_auto_regexes_compiled, false, memory_order_release);
    }
}

#ifdef HAVE_STRPTIME
static const char *ASDF_TIME_SFMT_ISO[] = {"%Y-%m-%d %H:%M:%S", "%Y-%m-%d"};
static const char *ASDF_TIME_SFMT_YDAY[] = {"%Y:%j:%H:%M:%S", "%Y:%j"};
static const char *ASDF_TIME_SFMT_UNIX[] = {"%s"};

#define check_format_strptime(TYPE, BUF, TM, HAS_TIME, STATUS) \
    { \
        size_t idx = 0; \
        do { \
            (STATUS) = strptime((BUF), (TYPE)[idx], (TM)); \
            if ((STATUS)) { \
                (HAS_TIME) = true; \
                break; \
            } \
        } while (idx++ && idx < ARRAY_SIZE(TYPE)); \
    }

#define JD_B1900 2415020.31352
#define JD_MJD 2400000.5
#define JD_J2000 2451545.0
#define JD_UNIX_EPOCH 2440587.5
/* matplotlib "plot_date" epoch: JD of 0001-01-01 00:00:00 UTC minus one day,
 * i.e. a plot_date value is the number of days from 0001-01-01 UTC plus one. */
#define JD_PLOT_DATE_EPOCH 1721424.5

/*
 * Epochs (as Julian Dates) for the "seconds from epoch" formats.  Each JD below
 * is the Julian Date of the epoch's calendar instant, anchored on
 * JD_UNIX_EPOCH (JD of 1970-01-01 00:00:00).  unix_tai reuses JD_UNIX_EPOCH
 * (same 1970-01-01 epoch, but the TAI scale).
 *
 * Epoch dates/scales are from astropy's TimeFromEpoch subclasses in
 * ``astropy/time/formats.py``
 *
 * astropy runs gps/unix_tai/cxcsec/tai_seconds on the TAI or TT scale; libasdf
 * has no leap-second table, so the computed calendar instant is really the
 * reading in the format's own timescale (offset from UTC by the
 * leap-second/scale difference), matching the best-effort treatment already
 * applied to `unix`.  galexsec and utime are UTC (leap seconds ignored, like
 * unix).
 */
#define JD_GPS_EPOCH (2444244.5 + 19.0 / 86400.0) /* 1980-01-06 00:00:19 TAI */
#define JD_GALEXSEC_EPOCH 2444244.5               /* 1980-01-06 00:00:00 UTC */
#define JD_CXCSEC_EPOCH 2450814.5                 /* 1998-01-01 00:00:00 TT */
#define JD_TAI_SECONDS_EPOCH 2436204.5            /* 1958-01-01 00:00:00 TAI */
#define JD_UTIME_EPOCH 2443874.5                  /* 1979-01-01 00:00:00 UTC */

/* Calendar constants */
static const double JD_GREGORIAN_START = 2299161.0;
static const double JD_CORRECTION_REF = 1867216.25;
static const double JD_CALENDAR_OFFSET = 122.1;
static const int JD_BASE_YEAR = 4716;
static const double JD_YEAR_LENGTH = 365.25;
static const double GREGORIAN_OFFSET = (int)1524.0;

static const double AVG_MONTH_LENGTH = 30.6001;
static const double AVG_YEAR_LENGTH = 365.242198781;
static const double DAYS_IN_CENTURY = 36524.2198781;
static const int SECONDS_PER_DAY = 86400;
static const int SECONDS_PER_HOUR = 3600;
static const int SECONDS_PER_MINUTE = 60;


/* Julian Date to Gregorian calendar conversion */
static void julian_to_tm(const double jd, struct tm *t, time_t *nanoseconds) {
    const double jd_shift = jd + 0.5;
    const int jd_int = (int)jd_shift;
    const double day_fraction = jd_shift - jd_int;

    int jd_adjust;
    if (jd_int < JD_GREGORIAN_START) {
        jd_adjust = jd_int;
    } else {
        const int leap_adjust = (int)((jd_int - JD_CORRECTION_REF) / DAYS_IN_CENTURY);
        jd_adjust = jd_int + 1 + leap_adjust - leap_adjust / 4;
    }

    const int calendar_day = jd_adjust + GREGORIAN_OFFSET;
    const int year_base = (int)((calendar_day - JD_CALENDAR_OFFSET) / JD_YEAR_LENGTH);
    const int days_in_years = (int)(JD_YEAR_LENGTH * year_base);
    const int month_base = (int)((calendar_day - days_in_years) / AVG_MONTH_LENGTH);

    const int day = calendar_day - days_in_years - (int)(AVG_MONTH_LENGTH * month_base) +
                    day_fraction;
    const int month = month_base < 14 ? month_base - 1 : month_base - 13;
    const int year = month > 2 ? year_base - JD_BASE_YEAR : year_base - JD_BASE_YEAR - 1;

    const double total_seconds = day_fraction * SECONDS_PER_DAY + 0.5;
    const int hour = (int)(total_seconds / SECONDS_PER_HOUR);
    const int minute = (int)((total_seconds - hour * SECONDS_PER_HOUR) / SECONDS_PER_MINUTE);
    const double seconds_whole = total_seconds - hour * SECONDS_PER_HOUR -
                                 minute * SECONDS_PER_MINUTE;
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


static void mjd_to_tm(const double mjd, struct tm *t, time_t *nsec) {
    const double jd = mjd + JD_MJD;
    julian_to_tm(jd, t, nsec);
}


static double besselian_to_julian(const double b) {
    return JD_B1900 + AVG_YEAR_LENGTH * (b - 1900.0);
}


/* Julian epoch (jyear) to Julian Date: J2000.0 == JD 2451545.0, one Julian year
 * is exactly 365.25 days. */
static double julian_epoch_to_jd(const double j) {
    return JD_J2000 + JD_YEAR_LENGTH * (j - 2000.0);
}


static int asdf_time_parse_std(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    struct tm tm = {0};
    char tz_sign = 0;
    int tz_hour = 0;
    int tz_min = 0;
    long nsec = 0;
    bool has_time = false;
    char *rest = NULL;
    char *buf = strdup(time->value);
    int ret = -1;

    if (!buf) {
        ASDF_ERROR_OOM(NULL);
        goto cleanup;
    }

    /* Normalize separators (replace 'T' or 't' with space) */
    for (char *c = buf; *c; ++c) {
        if (*c == 'T' || *c == 't')
            *c = ' ';
    }

    switch (time->format) {
    case ASDF_TIME_FORMAT_DATETIME:
    case ASDF_TIME_FORMAT_ISO:
    case ASDF_TIME_FORMAT_ISOT:
    case ASDF_TIME_FORMAT_YMDHMS:
    case ASDF_TIME_FORMAT_DATETIME64:
        /* ymdhms and datetime64 have no scalar ASDF representation of their own;
         * astropy stores them (like isot) as an ISO-8601 string. */
        check_format_strptime(ASDF_TIME_SFMT_ISO, buf, &tm, has_time, rest);
        break;
    case ASDF_TIME_FORMAT_YDAY:
        check_format_strptime(ASDF_TIME_SFMT_YDAY, buf, &tm, has_time, rest);
        break;
    case ASDF_TIME_FORMAT_UNIX:
        check_format_strptime(ASDF_TIME_SFMT_UNIX, buf, &tm, has_time, rest);
        break;
    default:
        goto cleanup;
    }

    if (!rest) {
        goto cleanup;
    }

    /* Handle optional fractional seconds */
    if (has_time) {
        const char *dot = strchr(rest, '.');
        if (dot) {
            double frac = 0;
            sscanf(dot, "%lf", &frac);
            nsec = (long)((frac - (int)frac) * 1e9);
        }

        /* Handle timezone offsets (Z/z = Zulu is ignored, just don't add any offset) */
        const char *tz = strpbrk(rest, "+-");
        if (tz && (*tz == '+' || *tz == '-')) {
            tz_sign = *tz == '-' ? -1 : 1;
            if (sscanf(tz + 1, "%2d:%2d", &tz_hour, &tz_min) < 1)
                sscanf(tz + 1, "%2d", &tz_hour);
        }
    }

    /* Convert to time_t and adjust for time zone */
    time_t t = timegm(&tm);
    if (t == (time_t)-1) {
        goto cleanup;
    }

    t -= tz_sign * (tz_hour * SECONDS_PER_HOUR + tz_min * SECONDS_PER_MINUTE);

    time->info.tm = *gmtime(&t);
    time->info.ts.tv_sec = t;
    time->info.ts.tv_nsec = nsec;
    ret = 0;
cleanup:
    free(buf);
    return ret;
}


static int asdf_time_parse_fits(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    struct tm tm = {0};
    long nsec = 0;
    int year = 0;
    int mon = 1;
    int day = 1;
    int hour = 0;
    int min = 0;
    int sec = 0;
    int ret = -1;
    char *buf = strdup(time->value);

    if (!buf) {
        ASDF_ERROR_OOM(NULL);
        goto cleanup;
    }

    /* Normalize the date/time separator (FITS uses 'T') to a space */
    for (char *c = buf; *c; ++c) {
        if (*c == 'T' || *c == 't')
            *c = ' ';
    }

    /* Scan the fields directly rather than via strptime: the FITS "long" year
     * form carries an explicit sign and up to five digits, which strptime's
     * %Y cannot parse portably.  A plain "%d" handles the sign, leading zeros,
     * and both the four- and five-digit widths.  A date-only value matches the
     * first three fields, leaving the time at midnight. */
    int matched = sscanf(buf, "%d-%d-%d %d:%d:%d", &year, &mon, &day, &hour, &min, &sec);
    if (matched < 3)
        goto cleanup;

    if (matched >= 6) {
        const char *dot = strchr(buf, '.');
        if (dot) {
            double frac = 0;
            sscanf(dot, "%lf", &frac);
            nsec = (long)(frac * 1e9);
        }
    }

    tm.tm_year = year - 1900;
    tm.tm_mon = mon - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_sec = sec;

    time_t t = timegm(&tm);
    if (t == (time_t)-1)
        goto cleanup;

    time->info.tm = *gmtime(&t);
    time->info.ts.tv_sec = t;
    time->info.ts.tv_nsec = nsec;
    ret = 0;
cleanup:
    free(buf);
    return ret;
}


static int asdf_time_parse_jd(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    const double jd = strtod(time->value, NULL);
    struct tm jd_tm;
    time_t t_sec;
    time_t t_nsec = 0;

    julian_to_tm(jd, &jd_tm, &t_nsec);
    t_sec = timegm(&jd_tm);
    time->info.tm = jd_tm;
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


static int asdf_time_parse_plot_date(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    const double jd = strtod(time->value, NULL) + JD_PLOT_DATE_EPOCH;
    struct tm tm;
    time_t t_nsec = 0;

    julian_to_tm(jd, &tm, &t_nsec);
    const time_t t_sec = timegm(&tm);

    time->info.tm = tm;
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


/* Seconds-from-epoch formats (gps, unix_tai, cxcsec, galexsec, tai_seconds,
 * utime): the value is a count of SI seconds since a fixed epoch (given as a
 * Julian Date).  See the epoch #defines for the leap-second/scale caveat. */
static int asdf_time_parse_epoch_seconds(asdf_time_t *time, double epoch_jd) {
    if (UNLIKELY(!time))
        return -1;

    const double jd = strtod(time->value, NULL) / SECONDS_PER_DAY + epoch_jd;
    struct tm tm;
    time_t t_nsec = 0;

    julian_to_tm(jd, &tm, &t_nsec);
    const time_t t_sec = timegm(&tm);

    time->info.tm = tm;
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


static int asdf_time_parse_mjd(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    const double mjd = strtod(time->value, NULL);
    struct tm mjd_tm;
    time_t t_nsec = 0;
    mjd_to_tm(mjd, &mjd_tm, &t_nsec);
    const time_t t_sec = timegm(&mjd_tm);

    time->info.tm = mjd_tm;
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


static int asdf_time_parse_byear(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    char *s = time->value;

    if (s && (*s == 'B' || *s == 'b'))
        s++; /* strip optional B prefix from bare-scalar Besselian epoch notation */

    const double byear = strtod(s, NULL);
    const double jd = besselian_to_julian(byear);
    struct tm tm;
    time_t t_nsec = 0;

    julian_to_tm(jd, &tm, &t_nsec);
    const time_t t_sec = timegm(&tm);

    time->info.tm = *gmtime(&t_sec);
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


static inline bool is_leap_year(int year) {
    return year % 4 == 0 && ((year % 100 != 0) || (year % 400 == 0));
}


static int asdf_time_parse_jyear(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    char *s = time->value;

    if (s && (*s == 'J' || *s == 'j'))
        s++; /* strip optional J prefix from bare-scalar Julian epoch notation */

    const double jyear = strtod(s, NULL);
    const double jd = julian_epoch_to_jd(jyear);
    struct tm tm;
    time_t t_nsec = 0;

    julian_to_tm(jd, &tm, &t_nsec);
    const time_t t_sec = timegm(&tm);

    time->info.tm = *gmtime(&t_sec);
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}


static int asdf_time_parse_decimalyear(asdf_time_t *time) {
    if (UNLIKELY(!time))
        return -1;

    const double decimalyear = strtod(time->value, NULL);
    const int year = (int)floor(decimalyear);

    /* Compute the Julian Date at the start (Jan 1, 00:00) of the integer year
     * via the unix epoch, then add the year fraction scaled by the actual
     * length of that (possibly leap) year. */
    struct tm year_start = {0};
    year_start.tm_year = year - 1900;
    year_start.tm_mon = 0;
    year_start.tm_mday = 1;
    const time_t year_start_sec = timegm(&year_start);
    const double jd_year_start = (double)year_start_sec / SECONDS_PER_DAY + JD_UNIX_EPOCH;
    const int days_in_year = is_leap_year(year) ? 366 : 365;
    const double jd = jd_year_start + (decimalyear - year) * days_in_year;

    struct tm tm;
    time_t t_nsec = 0;
    julian_to_tm(jd, &tm, &t_nsec);
    const time_t t_sec = timegm(&tm);

    time->info.tm = *gmtime(&t_sec);
    time->info.ts.tv_sec = t_sec;
    time->info.ts.tv_nsec = t_nsec;
    return 0;
}

#else
#warning "strptime() not available, times will not be parsed"
static int asdf_time_parse_std(asdf_time_t *time) {
    if (time) {
        time->info.ts.tv_sec = 0;
        time->info.ts.tv_nsec = 0;
    }
    return 0;
}
#endif


int asdf_time_parse(asdf_time_t *time) {
    int status = -1;

    switch (time->format) {
    case ASDF_TIME_FORMAT_YDAY:
    case ASDF_TIME_FORMAT_ISO:
    case ASDF_TIME_FORMAT_ISOT:
    case ASDF_TIME_FORMAT_DATETIME:
    case ASDF_TIME_FORMAT_YMDHMS:
    case ASDF_TIME_FORMAT_DATETIME64:
    case ASDF_TIME_FORMAT_UNIX:
        status = asdf_time_parse_std(time);
        break;
    case ASDF_TIME_FORMAT_FITS:
        status = asdf_time_parse_fits(time);
        break;
    case ASDF_TIME_FORMAT_PLOT_DATE:
        status = asdf_time_parse_plot_date(time);
        break;
    case ASDF_TIME_FORMAT_GPS:
        status = asdf_time_parse_epoch_seconds(time, JD_GPS_EPOCH);
        break;
    case ASDF_TIME_FORMAT_UNIX_TAI:
        status = asdf_time_parse_epoch_seconds(time, JD_UNIX_EPOCH);
        break;
    case ASDF_TIME_FORMAT_CXCSEC:
        status = asdf_time_parse_epoch_seconds(time, JD_CXCSEC_EPOCH);
        break;
    case ASDF_TIME_FORMAT_GALEXSEC:
        status = asdf_time_parse_epoch_seconds(time, JD_GALEXSEC_EPOCH);
        break;
    case ASDF_TIME_FORMAT_TAI_SECONDS:
        status = asdf_time_parse_epoch_seconds(time, JD_TAI_SECONDS_EPOCH);
        break;
    case ASDF_TIME_FORMAT_UTIME:
        status = asdf_time_parse_epoch_seconds(time, JD_UTIME_EPOCH);
        break;
    case ASDF_TIME_FORMAT_MJD:
        status = asdf_time_parse_mjd(time);
        break;
    case ASDF_TIME_FORMAT_JD:
        status = asdf_time_parse_jd(time);
        break;
    case ASDF_TIME_FORMAT_BYEAR:
    case ASDF_TIME_FORMAT_BYEAR_STR:
        status = asdf_time_parse_byear(time);
        break;
    case ASDF_TIME_FORMAT_JYEAR:
    case ASDF_TIME_FORMAT_JYEAR_STR:
        status = asdf_time_parse_jyear(time);
        break;
    case ASDF_TIME_FORMAT_DECIMALYEAR:
        status = asdf_time_parse_decimalyear(time);
        break;
    default:
        break;
    }
    return status;
}


/*
 * Lookup table: asdf_time_format_t enum value -> YAML format name string
 */
static const char *const asdf_time_format_names[] = {
    [ASDF_TIME_FORMAT_ISO] = "iso",
    [ASDF_TIME_FORMAT_YDAY] = "yday",
    [ASDF_TIME_FORMAT_BYEAR] = "byear",
    [ASDF_TIME_FORMAT_JYEAR] = "jyear",
    [ASDF_TIME_FORMAT_DECIMALYEAR] = "decimalyear",
    [ASDF_TIME_FORMAT_JD] = "jd",
    [ASDF_TIME_FORMAT_MJD] = "mjd",
    [ASDF_TIME_FORMAT_GPS] = "gps",
    [ASDF_TIME_FORMAT_UNIX] = "unix",
    [ASDF_TIME_FORMAT_UTIME] = "utime",
    [ASDF_TIME_FORMAT_TAI_SECONDS] = "tai_seconds",
    [ASDF_TIME_FORMAT_CXCSEC] = "cxcsec",
    [ASDF_TIME_FORMAT_GALEXSEC] = "galexsec",
    [ASDF_TIME_FORMAT_UNIX_TAI] = "unix_tai",
    [ASDF_TIME_FORMAT_RESERVED1] = NULL,
    [ASDF_TIME_FORMAT_BYEAR_STR] = "byear_str",
    [ASDF_TIME_FORMAT_DATETIME] = "datetime",
    [ASDF_TIME_FORMAT_FITS] = "fits",
    [ASDF_TIME_FORMAT_ISOT] = "isot",
    [ASDF_TIME_FORMAT_JYEAR_STR] = "jyear_str",
    [ASDF_TIME_FORMAT_PLOT_DATE] = "plot_date",
    [ASDF_TIME_FORMAT_YMDHMS] = "ymdhms",
    [ASDF_TIME_FORMAT_DATETIME64] = "datetime64",
};


/*
 * Lookup table: asdf_time_scale_t enum value -> YAML scale name string
 */
static const char *const asdf_time_scale_names[] = {
    [ASDF_TIME_SCALE_UTC] = "utc",
    [ASDF_TIME_SCALE_TAI] = "tai",
    [ASDF_TIME_SCALE_TCB] = "tcb",
    [ASDF_TIME_SCALE_TCG] = "tcg",
    [ASDF_TIME_SCALE_TDB] = "tdb",
    [ASDF_TIME_SCALE_TT] = "tt",
    [ASDF_TIME_SCALE_UT1] = "ut1",
};


const char *asdf_time_format_string(asdf_time_format_t format) {
    const size_t nformats = ARRAY_SIZE(asdf_time_format_names);

    /* Out-of-range (including a negative cast to a large size_t) yields
     * NULL
     */
    if ((size_t)format >= nformats)
        return NULL;

    return asdf_time_format_names[format];
}


/*
 * The schema's ``format`` field only permits the "standard" formats; the
 * "other" astropy formats (fits, isot, datetime, plot_date, ymdhms,
 * datetime64, jyear_str, byear_str) may appear only in ``base_format``.  The
 * following helpers implement that split: an "other" format is mapped to a
 * standard wire format for the ``format`` field, and recorded verbatim in
 * ``base_format``.
 */

/* Map an effective format to the standard format used in the wire ``format``
 * field.  Standard formats map to themselves. */
static asdf_time_format_t asdf_time_standard_format(asdf_time_format_t format) {
    switch (format) {
    case ASDF_TIME_FORMAT_ISOT:
    case ASDF_TIME_FORMAT_FITS:
    case ASDF_TIME_FORMAT_DATETIME:
    case ASDF_TIME_FORMAT_PLOT_DATE:
    case ASDF_TIME_FORMAT_YMDHMS:
    case ASDF_TIME_FORMAT_DATETIME64:
        return ASDF_TIME_FORMAT_ISO;
    case ASDF_TIME_FORMAT_JYEAR_STR:
        return ASDF_TIME_FORMAT_JYEAR;
    case ASDF_TIME_FORMAT_BYEAR_STR:
        return ASDF_TIME_FORMAT_BYEAR;
    default:
        return format;
    }
}


/* True if ``format`` is one of the schema's ``other_format`` values (i.e. it is
 * not valid in the wire ``format`` field and must go in ``base_format``). */
static bool asdf_time_is_other_format(asdf_time_format_t format) {
    return asdf_time_standard_format(format) != format;
}


/* True for "other" formats that may carry a numeric value which must be
 * reformatted into a datetime string to be serialized under the standard (iso)
 * wire format.  Only plot_date has a well-defined numeric scalar form; ymdhms
 * and datetime64 are always stored as ISO strings (astropy converts them), and
 * a bare-integer datetime64 is unit-ambiguous, so neither is reformatted. */
static bool asdf_time_value_needs_reformat(asdf_time_format_t format) {
    return format == ASDF_TIME_FORMAT_PLOT_DATE;
}


/* True if the value is already one of the guessable datetime string forms
 * (iso/yday/byear/jyear/fits), and so can be written verbatim rather than
 * reformatted from a numeric value.  This distinguishes, e.g., a plot_date
 * stored as a raw float from one already read back as an ISO string. */
static bool asdf_time_value_is_datetime_string(const char *value) {
    compile_time_auto_regexes();
    for (size_t idx = 0; idx < TIME_AUTO_COUNT; idx++) {
        if (time_auto_regexes[idx].error != CREG_OK)
            continue;
        csview match[CREG_MAX_CAPTURES] = {0};
        if (cregex_match(&time_auto_regexes[idx], value, match) == CREG_OK)
            return true;
    }
    return false;
}


/* Helpers for format detection and range validation */

static bool asdf_time_format_parse(const char *name, asdf_time_format_t *out) {
    const size_t nformats = ARRAY_SIZE(asdf_time_format_names);
    for (size_t idx = 0; idx < nformats; idx++) {
        if (asdf_time_format_names[idx] && !strcmp(name, asdf_time_format_names[idx])) {
            *out = (asdf_time_format_t)idx;
            return true;
        }
    }
    return false;
}


static bool asdf_time_scale_parse(const char *name, asdf_time_scale_t *out) {
    const size_t nscales = ARRAY_SIZE(asdf_time_scale_names);
    for (size_t idx = 0; idx < nscales; idx++) {
        if (asdf_time_scale_names[idx] && !strcmp(name, asdf_time_scale_names[idx])) {
            *out = (asdf_time_scale_t)idx;
            return true;
        }
    }
    return false;
}


/* Return the auto-detect pattern index whose type matches, or -1 if none. */
static int find_auto_pattern_idx(asdf_time_format_t type) {
    for (size_t idx = 0; idx < TIME_AUTO_COUNT; idx++) {
        if (time_auto_patterns[idx].type == type)
            return (int)idx;
    }
    return -1;
}


/* Actually should be 10 but use 16 to be word-aligned */
#define MAX_INT_DIGITS 16


/* Extract an integer from a non-null-terminated csview. */
static inline int csview_to_int(csview csv) {
    char buf[MAX_INT_DIGITS];
    size_t n = csv.size < (int)sizeof(buf) - 1 ? csv.size : (int)sizeof(buf) - 1;
    memcpy(buf, csv.buf, n);
    buf[n] = '\0';
    // Should be able to get away with atoi here since already checked by
    // the regexps
    return atoi(buf);
}


static void validate_iso_time_ranges(asdf_file_t *file, const char *cvs, csview *mat) {
    /* m[2]=month, m[3]=day, m[5]=hour, m[6]=minute, m[7]=second */
    if (mat[2].buf) {
        int mon = csview_to_int(mat[2]);
        if (mon < 1 || mon > 12)
            ASDF_LOG(
                file,
                ASDF_LOG_WARN,
                "iso_time value '%s': month %d out of range [01,12]",
                cvs,
                mon);
    }

    if (mat[3].buf) {
        // TODO: More calendar logic?
        int day = csview_to_int(mat[3]);
        if (day < 1 || day > 31)
            ASDF_LOG(
                file, ASDF_LOG_WARN, "iso_time value '%s': day %d out of range [01,31]", cvs, day);
    }

    if (mat[5].buf && csview_to_int(mat[5]) > 23)
        ASDF_LOG(file, ASDF_LOG_WARN, "iso_time value '%s': hour out of range [00,23]", cvs);

    if (mat[6].buf && csview_to_int(mat[6]) > 59)
        ASDF_LOG(file, ASDF_LOG_WARN, "iso_time value '%s': minute out of range [00,59]", cvs);

    if (mat[7].buf && csview_to_int(mat[7]) > 60)
        ASDF_LOG(file, ASDF_LOG_WARN, "iso_time value '%s': second out of range [00,60]", cvs);
}


static void validate_yday_ranges(asdf_file_t *file, const char *cvs, csview *mat) {
    /* m[1]=year, m[2]=day-of-year, m[3]=hour, m[4]=minute, m[5]=second */
    int year = 0;

    if (mat[1].buf)
        year = csview_to_int(mat[1]);

    if (mat[2].buf) {
        int yday = csview_to_int(mat[2]);
        if (yday < 1 || (is_leap_year(year) ? yday > 366 : yday > 365))
            ASDF_LOG(
                file,
                ASDF_LOG_WARN,
                "yday value '%s': day-of-year %d out of range [001,366]",
                cvs,
                yday);
    }

    if (mat[3].buf && csview_to_int(mat[3]) > 23)
        ASDF_LOG(file, ASDF_LOG_WARN, "yday value '%s': hour out of range [00,23]", cvs);

    if (mat[4].buf && csview_to_int(mat[4]) > 59)
        ASDF_LOG(file, ASDF_LOG_WARN, "yday value '%s': minute out of range [00,59]", cvs);

    if (mat[5].buf && csview_to_int(mat[5]) > 60)
        ASDF_LOG(file, ASDF_LOG_WARN, "yday value '%s': second out of range [00,60]", cvs);
}


/* Run capture-group range checks for patterns that support them. */
static void validate_datetime_ranges(asdf_file_t *file, int pat_idx, const char *vs, csview *m) {
    switch (pat_idx) {
    case TIME_AUTO_IDX_ISO:
    case TIME_AUTO_IDX_FITS:
        /* FITS shares the ISO capture-group layout (month/day/time in the same
         * positions); the signed long-year in group [1] is not range-checked. */
        validate_iso_time_ranges(file, vs, m);
        break;
    case TIME_AUTO_IDX_YDAY:
        validate_yday_ranges(file, vs, m);
        break;
    default:
        break;
    }
}


/* Render a parsed instant as an ISO-8601 "isot" string (``T`` separator).
 * Used to serialize the numeric "other" formats (e.g. plot_date) whose value
 * cannot be written verbatim under any of standard ASDF formats.  Returns 0
 * on success, -1 on failure. */
static int asdf_time_format_isot(const asdf_time_info_t *info, char *buf, size_t buflen) {
    struct tm tm = info->tm;
    size_t n = strftime(buf, buflen, "%Y-%m-%dT%H:%M:%S", &tm);
    if (n == 0)
        return -1;

    long nsec = info->ts.tv_nsec;
    if (nsec > 0) {
        char frac[16];
        int fn = snprintf(frac, sizeof(frac), ".%09ld", nsec);
        /* Trim trailing zeros from the fractional part for a compact value. */
        while (fn > 1 && frac[fn - 1] == '0')
            frac[--fn] = '\0';
        if (n + (size_t)fn < buflen)
            memcpy(buf + n, frac, (size_t)fn + 1);
    }

    return 0;
}


static asdf_value_t *asdf_time_serialize(
    asdf_file_t *file, const void *obj, UNUSED(const void *userdata)) {

    if (UNLIKELY(!file || !obj))
        return NULL;

    const asdf_time_t *t = obj;
    asdf_mapping_t *map = NULL;
    asdf_value_t *value = NULL;
    asdf_value_err_t err = ASDF_VALUE_ERR_EMIT_FAILURE;

    if (!t->value) {
        ASDF_LOG(file, ASDF_LOG_WARN, ASDF_TIME_TIME_TAG " requires a value");
        goto cleanup;
    }

    const size_t nformats = ARRAY_SIZE(asdf_time_format_names);
    if ((size_t)t->format >= nformats || !asdf_time_format_names[t->format]) {
        ASDF_LOG(file, ASDF_LOG_WARN, ASDF_TIME_TIME_TAG " unknown or reserved format type");
        goto cleanup;
    }

    map = asdf_mapping_create(file);
    if (!map)
        goto cleanup;

    /* Determine the effective format to serialize.  A J-/B-prefixed string
     * value stored under jyear/byear is really the jyear_str/byear_str "other"
     * form (astropy only accepts the prefixed strings under those formats), so
     * relabel it; it then flows through the "other" format handling below. */
    asdf_time_format_t eff = t->format;
    const char first = t->value[0];
    if ((first == 'J' || first == 'j') && eff == ASDF_TIME_FORMAT_JYEAR)
        eff = ASDF_TIME_FORMAT_JYEAR_STR;
    else if ((first == 'B' || first == 'b') && eff == ASDF_TIME_FORMAT_BYEAR)
        eff = ASDF_TIME_FORMAT_BYEAR_STR;

    /* A numeric "other" format (e.g. plot_date) cannot be written verbatim
     * under its string wire format, so reformat its value to an isot string
     * from the parsed calendar fields.  Skip this when the value is already a
     * datetime string (e.g. a plot_date just read back from the base_format
     * form, whose value is an ISO string), which is written verbatim. */
    const char *value_out = t->value;
    char value_buf[ASDF_TIME_TIMESTR_MAXLEN];
    if (asdf_time_value_needs_reformat(eff) && !asdf_time_value_is_datetime_string(t->value)) {
        asdf_time_t tmp = *t;
        if (asdf_time_parse(&tmp) != 0 ||
            asdf_time_format_isot(&tmp.info, value_buf, sizeof(value_buf)) != 0) {
            ASDF_LOG(
                file,
                ASDF_LOG_WARN,
                ASDF_TIME_TIME_TAG " could not reformat %s value '%s' for serialization",
                asdf_time_format_names[eff],
                t->value);
            goto cleanup;
        }
        value_out = value_buf;
    }

    /* Numeric values (e.g. jd, mjd, jyear) are written verbatim as plain
     * numbers to preserve their full precision; anything else is a string */
    if (asdf_yaml_scalar_is_number(value_out, strlen(value_out))) {
        value = asdf_value_of_plain_scalar(file, value_out);
        err = value ? asdf_mapping_set(map, "value", value) : ASDF_VALUE_ERR_OOM;
        value = NULL;
    } else {
        err = asdf_mapping_set_string0(map, "value", value_out);
    }

    if (err != ASDF_VALUE_OK)
        goto cleanup;

    /* The schema only permits standard formats in ``format``; an "other"
     * effective format is recorded in ``base_format`` instead, with ``format``
     * omitted (its guessable standard wire format is re-inferred from the
     * value on read, matching asdf-astropy).  A standard format is written
     * directly.
     */
    if (asdf_time_is_other_format(eff)) {
        err = asdf_mapping_set_string0(map, "base_format", asdf_time_format_names[eff]);
        if (err != ASDF_VALUE_OK)
            goto cleanup;
    } else {
        err = asdf_mapping_set_string0(map, "format", asdf_time_format_names[eff]);
        if (err != ASDF_VALUE_OK)
            goto cleanup;
    }

    /* Write scale only if non-UTC */
    if (t->scale != ASDF_TIME_SCALE_UTC) {
        const size_t nscales = ARRAY_SIZE(asdf_time_scale_names);
        if ((size_t)t->scale < nscales) {
            const char *scale = asdf_time_scale_names[t->scale];

            if (scale) {
                err = asdf_mapping_set_string0(map, "scale", scale);
                if (err != ASDF_VALUE_OK)
                    goto cleanup;
            }
        }
    }

    /* Write location only if any field is non-zero */
    if (t->location.longitude != 0.0 || t->location.latitude != 0.0 || t->location.height != 0.0) {
        asdf_mapping_t *loc_map = asdf_mapping_create(file);
        if (!loc_map)
            goto cleanup;

        err = asdf_mapping_set_double(loc_map, "longitude", t->location.longitude);
        if (err != ASDF_VALUE_OK) {
            asdf_mapping_destroy(loc_map);
            goto cleanup;
        }
        err = asdf_mapping_set_double(loc_map, "latitude", t->location.latitude);
        if (err != ASDF_VALUE_OK) {
            asdf_mapping_destroy(loc_map);
            goto cleanup;
        }
        err = asdf_mapping_set_double(loc_map, "height", t->location.height);
        if (err != ASDF_VALUE_OK) {
            asdf_mapping_destroy(loc_map);
            goto cleanup;
        }

        err = asdf_mapping_set_mapping(map, "location", loc_map);
        if (err != ASDF_VALUE_OK) {
            asdf_mapping_destroy(loc_map);
            goto cleanup;
        }
    }

    value = asdf_value_of_mapping(map);

cleanup:
    if (err != ASDF_VALUE_OK)
        asdf_mapping_destroy(map);

    return value;
}


/*
 * Determine the time format from an explicit ``format`` string, or guess it
 * from the value string when no explicit format is given.  Returns the
 * `asdf_time_format_t` value as an ``int``, or -1 if the format could not be
 * determined.  The return type is a signed ``int`` (not the enum) because
 * `asdf_time_format_t` may be an unsigned type, in which case a -1 enum value
 * would compare as a large positive number.
 *
 * The auto-detect/validation regexps mirror the schema's string-form patterns
 * (e.g. byear/jyear require a ``B``/``J`` prefix, etc.), so they only apply
 * when the original YAML value was a string.  Numeric values are accepted
 * as-is for the explicit format and cannot be guessed.
 */
static int validate_or_guess_time_format(
    asdf_value_t *value, const char *time_s, asdf_value_type_t time_type, const char *format_s) {

    asdf_time_format_t format;
    compile_time_auto_regexes();

    if (!format_s) {
        /* No explicit format: auto-detect from the value string.  This is only
         * possible for string values -- a bare number is ambiguous. */
        if (time_type == ASDF_VALUE_STRING) {
            for (size_t idx = 0; idx < TIME_AUTO_COUNT; idx++) {
                if (UNLIKELY(time_auto_regexes[idx].error != CREG_OK))
                    continue;
                csview match[CREG_MAX_CAPTURES] = {0};
                if (cregex_match(&time_auto_regexes[idx], time_s, match) != CREG_OK)
                    continue;
                validate_datetime_ranges(value->file, (int)idx, time_s, match);
                return (int)time_auto_patterns[idx].type;
            }
        }

        ASDF_LOG(
            value->file,
            ASDF_LOG_WARN,
            "could not guess format of time without explicit format '%s'",
            time_s);

        return -1;
    }

    /* Explicit format: look up the type by name directly. */
    if (!asdf_time_format_parse(format_s, &format)) {
        ASDF_LOG(value->file, ASDF_LOG_WARN, "unrecognized time format '%s'", format_s);
        return -1;
    }

    /* jyear_str / byear_str are only accepted for a string value beginning with
     * the corresponding 'J' / 'B' prefix, never a bare number.  (An unadorned
     * jyear / byear may itself carry a J/B-prefixed string, which parses the
     * same; these _str formats simply make that prefix mandatory.) */
    if (format == ASDF_TIME_FORMAT_JYEAR_STR || format == ASDF_TIME_FORMAT_BYEAR_STR) {
        const char prefix = (format == ASDF_TIME_FORMAT_JYEAR_STR) ? 'J' : 'B';
        const char lower = (char)(prefix + ('a' - 'A'));
        if (time_type != ASDF_VALUE_STRING || (time_s[0] != prefix && time_s[0] != lower)) {
            ASDF_LOG(
                value->file,
                ASDF_LOG_WARN,
                "time format '%s' requires a string value beginning with '%c'",
                format_s,
                prefix);
            return -1;
        }
    }

    /* Validate a string value against the format's auto-detect pattern, if one
     * exists.  This is informational only -- a mismatch is a warning, not an
     * error.  Numeric values have no such pattern and are left to the format
     * parser. */
    int pat_idx = find_auto_pattern_idx(format);
    if (time_type == ASDF_VALUE_STRING && pat_idx >= 0 &&
        time_auto_regexes[pat_idx].error == CREG_OK) {
        csview match[CREG_MAX_CAPTURES] = {0};
        if (cregex_match(&time_auto_regexes[pat_idx], time_s, match) != CREG_OK)
            ASDF_LOG(
                value->file,
                ASDF_LOG_WARN,
                "time value '%s' does not match expected format '%s'",
                time_s,
                format_s);
        else
            validate_datetime_ranges(value->file, pat_idx, time_s, match);
    }

    return (int)format;
}


static asdf_value_err_t asdf_time_deserialize(
    asdf_value_t *value, UNUSED(const void *userdata), void **out) {

    const char *value_s = NULL;
    const char *format_s = NULL;
    const char *scale_s = NULL;
    const char *base_format_s = NULL;
    asdf_time_scale_t scale = ASDF_TIME_SCALE_UTC;

    asdf_mapping_t *mapping = NULL;
    asdf_value_t *prop = NULL;
    asdf_value_err_t err = ASDF_VALUE_ERR_PARSE_FAILURE;

    asdf_time_t *time = calloc(1, sizeof(asdf_time_t));

    if (!time)
        return ASDF_VALUE_ERR_OOM;

    if (asdf_value_is_mapping(value)) {
        if (asdf_value_as_mapping(value, &mapping) != ASDF_VALUE_OK)
            goto failure;
        prop = asdf_mapping_get(mapping, "value");
        if (!prop)
            goto failure;
    } else {
        prop = value;
    }

    time->value = calloc(ASDF_TIME_TIMESTR_MAXLEN, sizeof(*time->value));

    if (!time->value) {
        if (prop && prop != value)
            asdf_value_destroy(prop);
        free(time);
        return ASDF_VALUE_ERR_OOM;
    }

    /* Capture the inferred type of the value for use later; an unquoted
     * ISO-like value may resolve as a YAML timestamp, but for present
     * purposes (see validate_or_guess_time_format) it is treated as a raw
     * string to parse according to the time's format */
    asdf_value_type_t value_type = asdf_value_get_type(prop);

    if (value_type == ASDF_VALUE_TIMESTAMP)
        value_type = ASDF_VALUE_STRING;

    /* Capture the original scalar text verbatim regardless of the inferred YAML
     * type; the raw representation is exactly what the time format parsers
     * expect, even if it parses as a decimal type. */
    if (asdf_value_as_scalar0(prop, &value_s) != ASDF_VALUE_OK || !value_s)
        goto failure;

    strncpy(time->value, value_s, ASDF_TIME_TIMESTR_MAXLEN - 1);

    if (prop != value) {
        asdf_value_destroy(prop);
        prop = NULL;
    }

    if (mapping) {
        /* format key is optional in a time mapping */
        prop = asdf_mapping_get(mapping, "format");
        if (prop) {
            if (ASDF_VALUE_OK != asdf_value_as_string0(prop, &format_s))
                goto failure;

            asdf_value_destroy(prop);
            prop = NULL;
        }

        /* scale key is also optional; defaults to UTC when absent */
        prop = asdf_mapping_get(mapping, "scale");
        if (prop) {
            if (ASDF_VALUE_OK != asdf_value_as_string0(prop, &scale_s))
                goto failure;

            if (!asdf_time_scale_parse(scale_s, &scale))
                ASDF_LOG(
                    value->file,
                    ASDF_LOG_WARN,
                    "unrecognized time scale '%s'; defaulting to utc",
                    scale_s);
            asdf_value_destroy(prop);
            prop = NULL;
        }

        /* base_format key is optional (added in time-1.2.0); it records the
         * object's real/original format and may be any standard or "other"
         * format name.  It is captured here and applied after parsing (below)
         * as the effective format, overriding the wire ``format``. */
        prop = asdf_mapping_get(mapping, "base_format");
        if (prop) {
            if (ASDF_VALUE_OK != asdf_value_as_string0(prop, &base_format_s))
                goto failure;

            asdf_value_destroy(prop);
            prop = NULL;
        }
    }

    int detected = validate_or_guess_time_format(value, time->value, value_type, format_s);

    if (detected < 0) {
        err = ASDF_VALUE_ERR_PARSE_FAILURE;
        goto failure;
    }

    asdf_time_format_t format = (asdf_time_format_t)detected;
    time->format = format;
    time->scale = scale;

    /* Parse the instant using the wire (parse) format: the value is stored in
     * that format's representation, even when base_format labels it as
     * something else (e.g. an astropy plot_date is stored as an iso string). */
    if (asdf_time_parse(time))
        ASDF_LOG(
            value->file,
            ASDF_LOG_WARN,
            "time format '%s' is not yet fully supported; value '%s' stored "
            "without a computed timestamp",
            asdf_time_format_names[format] ? asdf_time_format_names[format] : "(unknown)",
            time->value);

    /* base_format, when present, is the real/effective format; it overrides the
     * wire format as ``time->format`` (mirroring asdf-astropy). */
    if (base_format_s) {
        asdf_time_format_t base_format;
        if (asdf_time_format_parse(base_format_s, &base_format))
            time->format = base_format;
        else
            ASDF_LOG(
                value->file,
                ASDF_LOG_WARN,
                "unrecognized time base_format '%s'; ignoring",
                base_format_s);
    }

    *out = time;

    return ASDF_VALUE_OK;
failure:
    free(time->value);
    free(time);
    asdf_value_destroy(prop);
    return err;
}


static bool asdf_time_copy_impl(UNUSED(asdf_file_t *file), const void *src, void *dst) {
    const asdf_time_t *tm = src;
    asdf_time_t *copy = dst;

    *copy = *tm;
    copy->value = tm->value ? strdup(tm->value) : NULL;

    if (UNLIKELY(tm->value && !copy->value))
        return false;

    return true;
}


static void asdf_time_deinit_impl(void *value) {
    asdf_time_t *tm = (asdf_time_t *)value;
    free(tm->value);
    ZERO_MEMORY(tm, sizeof(*tm));
}


static const asdf_extension_vtab_t asdf_time_vtab = {
    .serialize = asdf_time_serialize,
    .deserialize = asdf_time_deserialize,
    .copy = asdf_time_copy_impl,
    .deinit = asdf_time_deinit_impl,
};


// clang-format off
/* tags[0] (1.4.0) is the version written; the older tags are recognized when
 * reading files produced against earlier ASDF Standard versions. */
ASDF_REGISTER_EXTENSION(
    time,
    asdf_time_t,
    &libasdf_software,
    &asdf_time_vtab,
    NULL,
    ASDF_TIME_TIME_TAG,
    ASDF_TIME_TIME_TAG_BASE "1.3.0",
    ASDF_TIME_TIME_TAG_BASE "1.2.0",
    ASDF_TIME_TIME_TAG_BASE "1.1.0",
    ASDF_TIME_TIME_TAG_BASE "1.0.0");
// clang-format on
