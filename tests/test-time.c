#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>

#include "munit.h"
#include "util.h"

#include "asdf/file.h"
#include "asdf/time/time.h"
#include "asdf/value.h"


/* The calendar fields of a time's derived info, in its own scale */
static struct tm time_tm(const asdf_time_t *time) {
    struct tm out = {0};
    assert_int(asdf_timestamp_to_tm(&time->timestamp, &out, false), ==, 0);
    return out;
}


MU_TEST(test_asdf_time) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    asdf_value_t *value = NULL;

    /* buffer for formatted time string */
    char time_str[255] = {0};

    const char *fixture_keys[] = {
        "t_iso",
        "t_datetime",
        "t_yday",
        "t_unix",
        "t_jd",
        "t_mjd",
        "t_byear",
    };

    asdf_time_t *tm = NULL;

    for (size_t idx = 0; idx < sizeof(fixture_keys) / sizeof(fixture_keys[0]); idx++) {
        const char *key = fixture_keys[idx];
        assert_true(asdf_is_time(file, key));

        value = asdf_get_value(file, key);
        assert_not_null(value);

        asdf_value_err_t err = asdf_value_as_time(value, &tm);
        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed: %s\n", key);
            asdf_time_destroy(tm);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_not_null(tm->value);

        struct tm fields = time_tm(tm);
        strftime(time_str, sizeof(time_str), "%m/%d/%Y %T", &fields);
        printf("[%zu] key: %10s, value: %30s,  time: %10s\n", idx, key, tm->value, time_str);

        asdf_time_destroy(tm);
        tm = NULL;
        memset(time_str, 0, sizeof(time_str));
        asdf_value_destroy(value);
        value = NULL;
    }

    asdf_close(file);

    return MUNIT_OK;
}


MU_TEST(test_asdf_time_serialize) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    assert_not_null(path);

    /* Write a time value to a new file */
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    char time_value[] = "2025-10-14T13:26:41.0000";
    asdf_time_t time_obj = {
        .value = time_value,
        .format = ASDF_TIME_FORMAT_ISO,
        .scale = ASDF_TIME_SCALE_UTC,
    };

    asdf_value_err_t err = asdf_set_time(file, "t_write", &time_obj);
    assert_int(err, ==, ASDF_VALUE_OK);

    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    /* Re-open and verify the round-trip */
    file = asdf_open(path, "r");
    assert_not_null(file);

    assert_true(asdf_is_time(file, "t_write"));

    asdf_time_t *t_out = NULL;
    err = asdf_get_time(file, "t_write", &t_out);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    assert_not_null(t_out->value);
    assert_string_equal(t_out->value, time_value);
    assert_int(t_out->format, ==, ASDF_TIME_FORMAT_ISO);

    asdf_time_destroy(t_out);
    asdf_close(file);

    return MUNIT_OK;
}


/**
 * Check that bare scalar time values (no explicit ``format`` key) have their
 * format auto-detected correctly, and that the parsed time info is sensible.
 * Also checks a mapping that has ``value`` but no ``format`` key.
 *
 * This test is expected to fail before the format-detection fixes are applied.
 */
MU_TEST(test_asdf_time_format_detection) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
        const char *expected_value;
        bool check_ts;
    } cases[] = {
        /* bare scalars: format must be inferred from value string */
        {"t_iso_bare", ASDF_TIME_FORMAT_ISO, "2025-10-14T13:26:41.0000", true},
        {"t_byear_bare", ASDF_TIME_FORMAT_BYEAR, "B2025.78707178", true},
        {"t_jyear_bare", ASDF_TIME_FORMAT_JYEAR, "J2025.78707178", false},
        {"t_yday_bare", ASDF_TIME_FORMAT_YDAY, "2025:287:13:26:41.0000", true},
        /* mapping without explicit format key */
        {"t_yday_map_no_format", ASDF_TIME_FORMAT_YDAY, "2025:287:13:26:41.0000", true},
        /* unquoted values that also resolve as YAML timestamps are still
         * parsed as time strings */
        {"t_iso_bare_unquoted", ASDF_TIME_FORMAT_ISO, "2025-10-14T13:26:41.0000", true},
        {"t_iso_map_unquoted", ASDF_TIME_FORMAT_ISO, "2025-10-14 13:26:41.0000", true},
        /* FITS long-year (signed, five-digit) is only auto-detected as fits;
         * an ordinary four-digit value would be guessed as iso instead */
        {"t_fits_long_bare", ASDF_TIME_FORMAT_FITS, "+12025-10-14T13:26:41.0000", true},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);

        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_not_null(tm->value);
        assert_string_equal(tm->value, cases[idx].expected_value);
        assert_int(tm->format, ==, cases[idx].expected_format);

        if (cases[idx].check_ts)
            assert_true(tm->timestamp.seconds > 0);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


#define NANOSECONDS_PER_SECOND 1000000000


/**
 * Check the derived ``timestamp`` (Unix time and calendar fields) of parsed times
 *
 * The expected Unix times are independent of the parser (computed with
 * Python's ``datetime``).  This includes regression tests for values that the
 * old ``strptime``-based parser got wrong: date-only values and times just
 * before the epoch were not parsed at all, and ``unix`` values were off by the
 * local UTC offset of the reader.
 *
 * It also includes regression tests for the Julian Date based formats, which
 * were 0.5 seconds late, two years early in January and February, and in the
 * Julian rather than the (proleptic) Gregorian calendar before 1582-10-15,
 * consistently with Astropy.
 *
 * A Julian Date as a ``double`` only has a precision of tens of microseconds,
 * so these are compared to within a tolerance.  The values given as other
 * counts (of seconds or years) are converted without going through a Julian
 * Date, and so must agree with astropy more closely.
 */
MU_TEST(test_asdf_time_timestamp) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        int64_t seconds;
        long nanoseconds;
        /* Expected tm fields: year, month (1-12), day, hour, minute, second */
        int fields[6];
        int wday;
        int yday;
        /* Allowed error in the instant, in nanoseconds */
        int64_t tolerance;
    } cases[] = {
        {"t_iso", 1760448401, 0, {2025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_datetime", 1760448401, 0, {2025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_yday", 1760448401, 0, {2025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_fits", 1760448401, 0, {2025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_fits_long", 317329968401, 0, {12025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_unix", 1760462801, 0, {2025, 10, 14, 17, 26, 41}, 2, 286, 0},
        {"t_iso_date_only", 1760400000, 0, {2025, 10, 14, 0, 0, 0}, 2, 286, 0},
        {"t_iso_no_seconds", 1760448360, 0, {2025, 10, 14, 13, 26, 0}, 2, 286, 0},
        {"t_iso_nanoseconds", 1760448401, 123456789, {2025, 10, 14, 13, 26, 41}, 2, 286, 0},
        {"t_iso_pre_epoch", -1, 0, {1969, 12, 31, 23, 59, 59}, 3, 364, 0},
        {"t_iso_pre_epoch_frac", -1, 500000000, {1969, 12, 31, 23, 59, 59}, 3, 364, 0},
        {"t_iso_utc_offset", 1760466401, 0, {2025, 10, 14, 18, 26, 41}, 2, 286, 0},
        {"t_iso_utc_offset_minutes", 1760428601, 250000000, {2025, 10, 14, 7, 56, 41}, 2, 286, 0},
        /* There is no leap second in Unix time, so it is read as the next */
        {"t_iso_leap_second", 1483228800, 0, {2017, 1, 1, 0, 0, 0}, 0, 0, 0},
        {"t_yday_date_only", 1760400000, 0, {2025, 10, 14, 0, 0, 0}, 2, 286, 0},
        {"t_yday_leap_year", 1735689599, 750000000, {2024, 12, 31, 23, 59, 59}, 2, 365, 0},
        {"t_fits_date_only", 1760400000, 0, {2025, 10, 14, 0, 0, 0}, 2, 286, 0},
        {"t_fits_negative_year", -62193657600, 0, {-1, 3, 1, 0, 0, 0}, 1, 59, 0},
        {"t_unix_int", 1760462801, 0, {2025, 10, 14, 17, 26, 41}, 2, 286, 0},
        {"t_unix_frac", 1760462801, 250000000, {2025, 10, 14, 17, 26, 41}, 2, 286, 0},
        {"t_unix_negative", -2, 500000000, {1969, 12, 31, 23, 59, 58}, 3, 364, 0},
        {"t_unix_exponent", 1760462801, 500000000, {2025, 10, 14, 17, 26, 41}, 2, 286, 0},
        {"t_jd", 1760448401, 20800000, {2025, 10, 14, 13, 26, 41}, 2, 286, 100000},
        {"t_jd_january", 1736942400, 0, {2025, 1, 15, 12, 0, 0}, 3, 14, 100000},
        {"t_mjd_leap_day", 1709164800, 0, {2024, 2, 29, 0, 0, 0}, 4, 59, 100000},
        {"t_jd_pre_gregorian", -14818723200, 0, {1500, 6, 1, 0, 0, 0}, 5, 151, 100000},
        /* These are from astropy, to within the rounding of the input value */
        {"t_gps", 1760448401, 20999908, {2025, 10, 14, 13, 26, 41}, 2, 286, 1000},
        {"t_byear", 1760448400, 861015264, {2025, 10, 14, 13, 26, 40}, 2, 286, 1000},
        {"t_jyear", 1760506096, 404525312, {2025, 10, 15, 5, 28, 16}, 3, 287, 1000},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;
        asdf_time_t *time = NULL;
        struct tm fields = {0};
        int64_t error = 0;
        asdf_value_err_t err = asdf_get_time(file, key, &time);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_get_time failed for '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        munit_logf(MUNIT_LOG_DEBUG, "checking '%s'", key);
        error = ((time->timestamp.seconds - cases[idx].seconds) *
                 NANOSECONDS_PER_SECOND) +
                (time->timestamp.nanoseconds - cases[idx].nanoseconds);
        if (error < -cases[idx].tolerance || error > cases[idx].tolerance) {
            munit_logf(
                MUNIT_LOG_ERROR,
                "'%s': expected %" PRId64 ".%09ld s, got %" PRId64 ".%09" PRId32 " s",
                key,
                cases[idx].seconds,
                cases[idx].nanoseconds,
                time->timestamp.seconds,
                time->timestamp.nanoseconds);
        }
        assert_int64(error, >=, -cases[idx].tolerance);
        assert_int64(error, <=, cases[idx].tolerance);
        fields = time_tm(time);
        assert_int(fields.tm_year + 1900, ==, cases[idx].fields[0]);
        assert_int(fields.tm_mon + 1, ==, cases[idx].fields[1]);
        assert_int(fields.tm_mday, ==, cases[idx].fields[2]);
        assert_int(fields.tm_hour, ==, cases[idx].fields[3]);
        assert_int(fields.tm_min, ==, cases[idx].fields[4]);
        assert_int(fields.tm_sec, ==, cases[idx].fields[5]);
        assert_int(fields.tm_wday, ==, cases[idx].wday);
        assert_int(fields.tm_yday, ==, cases[idx].yday);
        asdf_time_destroy(time);
    }

    /* As far as a timestamp can, also keeps how the value was written:
     * its UTC offset, and whether it was a date alone */
    asdf_time_t *time = NULL;
    assert_int(asdf_get_time(file, "t_iso_utc_offset", &time), ==, ASDF_VALUE_OK);
    assert_int(time->timestamp.utc_offset, ==, -18000);
    assert_uint32(time->timestamp.flags, ==, 0);
    asdf_time_destroy(time);
    assert_int(asdf_get_time(file, "t_iso_date_only", &time), ==, ASDF_VALUE_OK);
    assert_int(time->timestamp.utc_offset, ==, 0);
    assert_uint32(time->timestamp.flags, ==, ASDF_TIMESTAMP_DATE_ONLY);
    asdf_time_destroy(time);

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check that time values with an explicit ``format`` key produce the correct
 * ``format` enum value after deserialization.
 *
 * This test is expected to fail before the explicit-format lookup fix is
 * applied (the old code only set ``format`` when a regex pattern matched
 * the value string, so formats like ``byear`` whose values lack a ``B`` prefix
 * were silently mis-classified).
 */
MU_TEST(test_asdf_time_explicit_format_types) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
    } cases[] = {
        {"t_iso", ASDF_TIME_FORMAT_ISO},
        {"t_isot",     ASDF_TIME_FORMAT_ISOT},
        {"t_datetime", ASDF_TIME_FORMAT_DATETIME},
        {"t_yday",     ASDF_TIME_FORMAT_YDAY},
        {"t_byear",    ASDF_TIME_FORMAT_BYEAR},
        {"t_unix",     ASDF_TIME_FORMAT_UNIX},
        {"t_jd",       ASDF_TIME_FORMAT_JD},
        {"t_mjd",      ASDF_TIME_FORMAT_MJD},
        {"t_fits",     ASDF_TIME_FORMAT_FITS},
        {"t_fits_long", ASDF_TIME_FORMAT_FITS},
        {"t_ymdhms",   ASDF_TIME_FORMAT_YMDHMS},
        {"t_ymdhms_liberal", ASDF_TIME_FORMAT_YMDHMS},
        {"t_datetime64", ASDF_TIME_FORMAT_DATETIME64},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_int(tm->format, ==, cases[idx].expected_format);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check that ``jyear`` and ``decimalyear`` formats parse to a sensible
 * timestamp, and that a numeric (unquoted) value is captured verbatim from the
 * YAML rather than being re-stringified (which would lose precision).
 */
MU_TEST(test_asdf_time_jyear_decimalyear) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
        const char *expected_value;
        int expected_year;
    } cases[] = {
        /* string form: explicit J prefix is required for a string jyear */
        {"t_jyear",       ASDF_TIME_FORMAT_JYEAR,       "J2025.78707178", 2025},
        /* numeric form: a bare number is valid for jyear/decimalyear and the
         * verbatim scalar text is captured at full precision */
        {"t_jyear_num",   ASDF_TIME_FORMAT_JYEAR,       "1948.78707178",  1948},
        {"t_decimalyear", ASDF_TIME_FORMAT_DECIMALYEAR, "2025.5",         2025},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_not_null(tm->value);
        /* The numeric value must be captured verbatim. */
        assert_string_equal(tm->value, cases[idx].expected_value);
        assert_int(tm->format, ==, cases[idx].expected_format);
        assert_int(time_tm(tm).tm_year + 1900, ==, cases[idx].expected_year);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check the ``plot_date`` format (matplotlib ordinal days from an 0001-01-01
 * UTC epoch).  Two forms resolve to the effective PLOT_DATE format and the same
 * instant (2025-10-14 13:26:41 UTC, the ``t_jd`` fixture JD 2460963.060197):
 *   - the schema-valid form ``{value: <iso string>, base_format: plot_date}``
 *   - the liberal numeric form ``{format: plot_date, value: 739538.560197}``,
 *     which exercises the epoch-offset math in the parser.
 */
MU_TEST(test_asdf_time_plot_date) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        const char *expected_value;
    } cases[] = {
        {"t_plot_date", "2025-10-14T13:26:41.0000"},
        {"t_plot_date_num", "739538.560197"},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        asdf_value_t *value = asdf_get_value(file, cases[idx].key);
        assert_not_null(value);

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);
        assert_int(err, ==, ASDF_VALUE_OK);
        assert_not_null(tm);

        assert_string_equal(tm->value, cases[idx].expected_value);
        assert_int(tm->format, ==, ASDF_TIME_FORMAT_PLOT_DATE);
        assert_int(time_tm(tm).tm_year + 1900, ==, 2025);
        assert_int(time_tm(tm).tm_mon + 1, ==, 10);
        assert_int(time_tm(tm).tm_mday, ==, 14);
        assert_int(time_tm(tm).tm_hour, ==, 13);
        assert_int(time_tm(tm).tm_min, ==, 26);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check the "seconds from epoch" formats (gps, unix_tai, cxcsec, galexsec,
 * tai_seconds, utime).  Each fixture value is chosen to resolve to the same
 * instant (2025-10-14 13:26:41), confirming the correct epoch is applied.  (The
 * TAI/TT-scale formats ignore the leap-second offset, per the parser's
 * best-effort treatment.)
 */
MU_TEST(test_asdf_time_epoch_seconds) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
    } cases[] = {
        {"t_gps", ASDF_TIME_FORMAT_GPS},
        {"t_unix_tai", ASDF_TIME_FORMAT_UNIX_TAI},
        {"t_cxcsec", ASDF_TIME_FORMAT_CXCSEC},
        {"t_galexsec", ASDF_TIME_FORMAT_GALEXSEC},
        {"t_tai_seconds", ASDF_TIME_FORMAT_TAI_SECONDS},
        {"t_utime", ASDF_TIME_FORMAT_UTIME},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        asdf_value_t *value = asdf_get_value(file, cases[idx].key);
        assert_not_null(value);

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);
        assert_int(err, ==, ASDF_VALUE_OK);
        assert_not_null(tm);

        assert_int(tm->format, ==, cases[idx].expected_format);
        assert_int(time_tm(tm).tm_year + 1900, ==, 2025);
        assert_int(time_tm(tm).tm_mon + 1, ==, 10);
        assert_int(time_tm(tm).tm_mday, ==, 14);
        assert_int(time_tm(tm).tm_hour, ==, 13);
        assert_int(time_tm(tm).tm_min, ==, 26);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check ymdhms and datetime64: neither has a scalar ASDF representation of its
 * own, so both are stored (like isot) as an ISO string with the real format in
 * base_format.  Verify the effective format and that the instant parses, from
 * the base_format form and the liberal explicit-format form.
 */
MU_TEST(test_asdf_time_ymdhms_datetime64) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
    } cases[] = {
        {"t_ymdhms", ASDF_TIME_FORMAT_YMDHMS},
        {"t_ymdhms_liberal", ASDF_TIME_FORMAT_YMDHMS},
        {"t_datetime64", ASDF_TIME_FORMAT_DATETIME64},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        asdf_value_t *value = asdf_get_value(file, cases[idx].key);
        assert_not_null(value);

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);
        assert_int(err, ==, ASDF_VALUE_OK);
        assert_not_null(tm);

        assert_int(tm->format, ==, cases[idx].expected_format);
        assert_int(time_tm(tm).tm_year + 1900, ==, 2025);
        assert_int(time_tm(tm).tm_mon + 1, ==, 10);
        assert_int(time_tm(tm).tm_mday, ==, 14);
        assert_int(time_tm(tm).tm_hour, ==, 13);
        assert_int(time_tm(tm).tm_min, ==, 26);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Round-trip plot_date in both value representations:
 *
 *   1. a raw numeric value is reformatted to an ISO string on write (and the
 *      written mapping is schema-valid: no format key, base_format: plot_date);
 *   2. a value already in ISO-string form (as read back from the base_format
 *      form) is written verbatim; regression test against re-parsing the
 *      ISO string as a plot_date float.
 *
 * Both resolve to 2025-10-14 13:26:41.
 */
MU_TEST(test_asdf_time_plot_date_roundtrip) {
    /* The format each value is read in, to get the instant it represents */
    static const struct {
        const char *value;
        asdf_time_format_t parse_format;
    } cases[] = {
        /* numeric -> reformatted */
        {"739538.560197", ASDF_TIME_FORMAT_PLOT_DATE},
        /* already ISO -> verbatim */
        {"2025-10-14T13:26:41.0000", ASDF_TIME_FORMAT_ISO},
        /* numeric, before year 1000: the year must be zero-padded */
        {"36525.25", ASDF_TIME_FORMAT_PLOT_DATE},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
        assert_not_null(path);

        asdf_file_t *file = asdf_open(NULL);
        assert_not_null(file);

        char value_buf[64];
        strncpy(value_buf, cases[idx].value, sizeof(value_buf) - 1);
        value_buf[sizeof(value_buf) - 1] = '\0';
        asdf_time_t time_obj = {
            .value = value_buf,
            .format = ASDF_TIME_FORMAT_PLOT_DATE,
            .scale = ASDF_TIME_SCALE_UTC,
        };
        /* The instant the value represents, to compare with what is read back */
        asdf_time_t expected = time_obj;
        expected.format = cases[idx].parse_format;
        assert_int(asdf_time_parse(&expected), ==, 0);
        assert_int(asdf_set_time(file, "t_plot_date", &time_obj), ==, ASDF_VALUE_OK);
        assert_int(asdf_write_to(file, path), ==, 0);
        asdf_close(file);

        file = asdf_open(path, "r");
        assert_not_null(file);

        /* Written mapping is schema-valid: no format key, base_format plot_date. */
        asdf_value_t *raw = asdf_get_value(file, "t_plot_date");
        assert_not_null(raw);
        asdf_mapping_t *map = NULL;
        assert_int(asdf_value_as_mapping(raw, &map), ==, ASDF_VALUE_OK);
        assert_null(asdf_mapping_get(map, "format"));
        asdf_value_t *bf = asdf_mapping_get(map, "base_format");
        assert_not_null(bf);
        const char *bf_s = NULL;
        assert_int(asdf_value_as_string0(bf, &bf_s), ==, ASDF_VALUE_OK);
        assert_string_equal(bf_s, "plot_date");
        asdf_value_destroy(bf);
        asdf_value_destroy(raw);

        /* Reads back as plot_date at the expected instant. */
        asdf_time_t *t_out = NULL;
        assert_int(asdf_get_time(file, "t_plot_date", &t_out), ==, ASDF_VALUE_OK);
        assert_not_null(t_out);
        assert_int(t_out->format, ==, ASDF_TIME_FORMAT_PLOT_DATE);
        assert_int64(t_out->timestamp.seconds, ==, expected.timestamp.seconds);
        assert_int32(t_out->timestamp.nanoseconds, ==, expected.timestamp.nanoseconds);

        asdf_time_destroy(t_out);
        asdf_close(file);
    }

    return MUNIT_OK;
}


/**
 * Check that the optional ``scale`` mapping key is parsed (and defaults to UTC
 * when absent).
 */
MU_TEST(test_asdf_time_scale) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_scale_t expected_scale;
    } cases[] = {
        {"t_iso_tai", ASDF_TIME_SCALE_TAI},
        {"t_iso",     ASDF_TIME_SCALE_UTC},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_int(tm->scale, ==, cases[idx].expected_scale);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Round-trip a non-UTC ``scale`` through serialize + deserialize to confirm the
 * scale is both written and read back correctly.
 */
MU_TEST(test_asdf_time_scale_roundtrip) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    char time_value[] = "2025-10-14T13:26:41.0000";
    asdf_time_t time_obj = {
        .value = time_value,
        .format = ASDF_TIME_FORMAT_ISO,
        .scale = ASDF_TIME_SCALE_TAI,
    };

    asdf_value_err_t err = asdf_set_time(file, "t_scale", &time_obj);
    assert_int(err, ==, ASDF_VALUE_OK);

    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    assert_not_null(file);

    asdf_time_t *t_out = NULL;
    err = asdf_get_time(file, "t_scale", &t_out);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    assert_int(t_out->scale, ==, ASDF_TIME_SCALE_TAI);

    asdf_time_destroy(t_out);
    asdf_close(file);

    return MUNIT_OK;
}


/**
 * Check that the optional ``base_format`` key overrides the wire ``format`` as
 * the effective ``time->format``: a ``base_format`` value (whether an explicit
 * ``format``/``base_format`` pair, or an "other" format written with ``format``
 * omitted) collapses into the single effective format.  When absent, the
 * effective format is the wire/guessed format.
 */
MU_TEST(test_asdf_time_base_format) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
    } cases[] = {
        /* explicit format: iso + base_format: datetime -> effective datetime */
        {"t_iso_base_format", ASDF_TIME_FORMAT_DATETIME},
        /* format omitted, base_format: fits -> effective fits */
        {"t_fits", ASDF_TIME_FORMAT_FITS},
        /* no base_format -> effective is the wire format */
        {"t_iso", ASDF_TIME_FORMAT_ISO},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_int(tm->format, ==, cases[idx].expected_format);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Round-trip an "other" format (``datetime``) and confirm the *written* mapping
 * is schema-valid: the ``format`` field is omitted (its guessable wire format
 * is re-inferred on read) and the real format is recorded in ``base_format``.
 * It must then read back as the effective ``datetime`` format.
 */
MU_TEST(test_asdf_time_base_format_roundtrip) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    char time_value[] = "2025-10-14T13:26:41.0000";
    asdf_time_t time_obj = {
        .value = time_value,
        .format = ASDF_TIME_FORMAT_DATETIME,
        .scale = ASDF_TIME_SCALE_UTC,
    };

    asdf_value_err_t err = asdf_set_time(file, "t_base", &time_obj);
    assert_int(err, ==, ASDF_VALUE_OK);

    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    assert_not_null(file);

    /* Inspect the raw mapping: no "format" key (omitted, guessable), and
     * base_format carries the real "other" format, i.e. schema-valid. */
    asdf_value_t *raw = asdf_get_value(file, "t_base");
    assert_not_null(raw);
    asdf_mapping_t *map = NULL;
    assert_int(asdf_value_as_mapping(raw, &map), ==, ASDF_VALUE_OK);
    assert_null(asdf_mapping_get(map, "format"));
    asdf_value_t *bf = asdf_mapping_get(map, "base_format");
    assert_not_null(bf);
    const char *bf_str = NULL;
    assert_int(asdf_value_as_string0(bf, &bf_str), ==, ASDF_VALUE_OK);
    assert_string_equal(bf_str, "datetime");
    asdf_value_destroy(bf);
    asdf_value_destroy(raw);

    /* And it reads back as the effective datetime format. */
    asdf_time_t *t_out = NULL;
    err = asdf_get_time(file, "t_base", &t_out);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    assert_int(t_out->format, ==, ASDF_TIME_FORMAT_DATETIME);
    assert_string_equal(t_out->value, time_value);

    asdf_time_destroy(t_out);
    asdf_close(file);

    return MUNIT_OK;
}


/**
 * Round-trip a ``fits`` time with the FITS "long" year form (an explicit sign
 * plus five digits) to confirm the value string and format are preserved.
 */
MU_TEST(test_asdf_time_fits_roundtrip) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    char time_value[] = "+12025-10-14T13:26:41.0000";
    asdf_time_t time_obj = {
        .value = time_value,
        .format = ASDF_TIME_FORMAT_FITS,
        .scale = ASDF_TIME_SCALE_UTC,
    };

    asdf_value_err_t err = asdf_set_time(file, "t_fits", &time_obj);
    assert_int(err, ==, ASDF_VALUE_OK);

    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    assert_not_null(file);

    asdf_time_t *t_out = NULL;
    err = asdf_get_time(file, "t_fits", &t_out);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    assert_int(t_out->format, ==, ASDF_TIME_FORMAT_FITS);
    assert_string_equal(t_out->value, "+12025-10-14T13:26:41.0000");

    asdf_time_destroy(t_out);
    asdf_close(file);

    return MUNIT_OK;
}


/**
 * Check that time values tagged with older schema versions (time-1.0.0,
 * time-1.1.0) are still recognized and deserialized.
 */
MU_TEST(test_asdf_time_versions) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const char *const keys[] = {
        "t_iso_1_1_0",
        "t_iso_1_0_0",
    };

    for (size_t idx = 0; idx < sizeof(keys) / sizeof(keys[0]); idx++) {
        const char *key = keys[idx];
        assert_true(asdf_is_time(file, key));

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_int(tm->format, ==, ASDF_TIME_FORMAT_ISO);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Check the jyear_str / byear_str formats: they parse identically to jyear /
 * byear (from a J- / B-prefixed string), and are rejected for a numeric value.
 */
MU_TEST(test_asdf_time_jyear_byear_str) {
    const char *path = get_fixture_file_path("time.asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);

    static const struct {
        const char *key;
        asdf_time_format_t expected_format;
        int expected_year;
    } cases[] = {
        {"t_jyear_str", ASDF_TIME_FORMAT_JYEAR_STR, 2025},
        {"t_byear_str", ASDF_TIME_FORMAT_BYEAR_STR, 2025},
    };

    for (size_t idx = 0; idx < sizeof(cases) / sizeof(cases[0]); idx++) {
        const char *key = cases[idx].key;

        asdf_value_t *value = asdf_get_value(file, key);
        if (!value) {
            munit_logf(MUNIT_LOG_ERROR, "failed to get value at '%s'", key);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        asdf_time_t *tm = NULL;
        asdf_value_err_t err = asdf_value_as_time(value, &tm);

        if (err != ASDF_VALUE_OK) {
            munit_logf(MUNIT_LOG_ERROR, "asdf_value_as_time failed for '%s'", key);
            asdf_value_destroy(value);
            asdf_close(file);
            return MUNIT_FAIL;
        }

        assert_not_null(tm);
        assert_int(tm->format, ==, cases[idx].expected_format);
        assert_int(time_tm(tm).tm_year + 1900, ==, cases[idx].expected_year);

        asdf_time_destroy(tm);
        asdf_value_destroy(value);
    }

    /* A numeric value for jyear_str must be rejected. */
    asdf_value_t *bad = asdf_get_value(file, "t_jyear_str_bad");
    assert_not_null(bad);
    asdf_time_t *tm_bad = NULL;
    assert_int(asdf_value_as_time(bad, &tm_bad), !=, ASDF_VALUE_OK);
    asdf_value_destroy(bad);

    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Astropy-compatibility: a J-prefixed (Julian year) or B-prefixed (Besselian
 * year) string value is serialized with the jyear_str / byear_str format even
 * when stored as plain jyear / byear.
 */
MU_TEST(test_asdf_time_jyear_byear_str_serialize) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    assert_not_null(path);

    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    char jvalue[] = "J2000.0";
    asdf_time_t jtime = {.value = jvalue, .format = ASDF_TIME_FORMAT_JYEAR};
    assert_int(asdf_set_time(file, "t_jy", &jtime), ==, ASDF_VALUE_OK);

    char bvalue[] = "B1950.0";
    asdf_time_t btime = {.value = bvalue, .format = ASDF_TIME_FORMAT_BYEAR};
    assert_int(asdf_set_time(file, "t_by", &btime), ==, ASDF_VALUE_OK);

    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    assert_not_null(file);

    asdf_time_t *t_out = NULL;
    assert_int(asdf_get_time(file, "t_jy", &t_out), ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    /* jyear + "J..." was written as jyear_str, so it reads back as jyear_str */
    assert_int(t_out->format, ==, ASDF_TIME_FORMAT_JYEAR_STR);
    assert_string_equal(t_out->value, jvalue);
    asdf_time_destroy(t_out);

    t_out = NULL;
    assert_int(asdf_get_time(file, "t_by", &t_out), ==, ASDF_VALUE_OK);
    assert_not_null(t_out);
    assert_int(t_out->format, ==, ASDF_TIME_FORMAT_BYEAR_STR);
    assert_string_equal(t_out->value, bvalue);
    asdf_time_destroy(t_out);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST_SUITE(
    test_asdf_time_extension,
    MU_RUN_TEST(test_asdf_time),
    MU_RUN_TEST(test_asdf_time_serialize),
    MU_RUN_TEST(test_asdf_time_format_detection),
    MU_RUN_TEST(test_asdf_time_timestamp),
    MU_RUN_TEST(test_asdf_time_explicit_format_types),
    MU_RUN_TEST(test_asdf_time_jyear_decimalyear),
    MU_RUN_TEST(test_asdf_time_plot_date),
    MU_RUN_TEST(test_asdf_time_plot_date_roundtrip),
    MU_RUN_TEST(test_asdf_time_epoch_seconds),
    MU_RUN_TEST(test_asdf_time_ymdhms_datetime64),
    MU_RUN_TEST(test_asdf_time_scale),
    MU_RUN_TEST(test_asdf_time_scale_roundtrip),
    MU_RUN_TEST(test_asdf_time_base_format),
    MU_RUN_TEST(test_asdf_time_base_format_roundtrip),
    MU_RUN_TEST(test_asdf_time_fits_roundtrip),
    MU_RUN_TEST(test_asdf_time_versions),
    MU_RUN_TEST(test_asdf_time_jyear_byear_str),
    MU_RUN_TEST(test_asdf_time_jyear_byear_str_serialize)
);


MU_RUN_SUITE(test_asdf_time_extension);
