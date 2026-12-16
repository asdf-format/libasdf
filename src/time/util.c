/**
 * General-purpose calendar and time utilities
 *
 * The civil <-> days conversions are Howard Hinnant's public domain
 * algorithms (https://howardhinnant.github.io/date_algorithms.html), which
 * work for any date in the proleptic Gregorian calendar representable in the
 * integer types used.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdbool.h>
#include <stdint.h>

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

// NOLINTEND(readability-magic-numbers)
