#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* for memmem */
#endif
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <libfyaml.h>

#include "asdf/core/asdf.h"
#include "asdf/core/ndarray.h"
#include "asdf/file.h"
#include "asdf/value.h"

#include "munit.h"
#include "util.h"


#define CHECK_VALUE_TYPE(key, expected_type) \
    do { \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        asdf_value_type_t __type = asdf_value_get_type(__value); \
        assert_int(__type, ==, (expected_type)); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_get_type) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    assert_int(asdf_value_get_type(NULL), ==, ASDF_VALUE_UNKNOWN);
    CHECK_VALUE_TYPE("single_quoted", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("double_quoted", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("plain", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("literal", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("folded", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("false", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("False", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("FALSE", ASDF_VALUE_BOOL);
    // Parsed as uint8 but can be read as bool
    CHECK_VALUE_TYPE("false0", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("true", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("True", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("TRUE", ASDF_VALUE_BOOL);
    // Parsed as uint8 but can be read as bool
    CHECK_VALUE_TYPE("true1", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("null", ASDF_VALUE_NULL);
    CHECK_VALUE_TYPE("Null", ASDF_VALUE_NULL);
    CHECK_VALUE_TYPE("NULL", ASDF_VALUE_NULL);
    CHECK_VALUE_TYPE("empty", ASDF_VALUE_NULL);
    CHECK_VALUE_TYPE("int8", ASDF_VALUE_INT8);
    CHECK_VALUE_TYPE("int16", ASDF_VALUE_INT16);
    CHECK_VALUE_TYPE("int32", ASDF_VALUE_INT32);
    CHECK_VALUE_TYPE("int64", ASDF_VALUE_INT64);
    CHECK_VALUE_TYPE("uint8", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("uint16", ASDF_VALUE_UINT16);
    CHECK_VALUE_TYPE("uint32", ASDF_VALUE_UINT32);
    CHECK_VALUE_TYPE("uint64", ASDF_VALUE_UINT64);
    CHECK_VALUE_TYPE("bigint", ASDF_VALUE_UNKNOWN);
    CHECK_VALUE_TYPE("float32", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float64", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("bigfloat", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("inf", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("Inf", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("INF", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("pos_inf", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("neg_inf", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("neg_Inf", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("neg_INF", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("nan", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("NaN", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("NAN", ASDF_VALUE_DOUBLE);
    // Not valid YAML 1.1 float spellings; plain strings (same as PyYAML)
    CHECK_VALUE_TYPE("bad_inf", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("neg_nan", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("pos_nan", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_inf", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_Inf", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_neg_inf", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_infinity", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_nan", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bare_NaN", ASDF_VALUE_STRING);
    // YAML 1.1 bools
    CHECK_VALUE_TYPE("yes", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("No", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("ON", ASDF_VALUE_BOOL);
    CHECK_VALUE_TYPE("off", ASDF_VALUE_BOOL);
    // y/n are bools in the YAML 1.1 spec but not in PyYAML; we follow PyYAML
    CHECK_VALUE_TYPE("y", ASDF_VALUE_STRING);
    // YAML 1.1 ints
    CHECK_VALUE_TYPE("bin", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("neg_bin", ASDF_VALUE_INT8);
    CHECK_VALUE_TYPE("oct", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("hex", ASDF_VALUE_UINT8);
    CHECK_VALUE_TYPE("int_underscores", ASDF_VALUE_UINT32);
    CHECK_VALUE_TYPE("base60", ASDF_VALUE_UINT32);
    CHECK_VALUE_TYPE("neg_base60", ASDF_VALUE_INT8);
    // Not ints in YAML 1.1 (0o17 is a YAML 1.2 octal)
    CHECK_VALUE_TYPE("yaml12_oct", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("not_oct", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("bad_base60", ASDF_VALUE_STRING);
    // YAML 1.1 floats; float_no_dot and float_unsigned_exp are strictly
    // strings in YAML 1.1, but are accepted as floats for leniency
    CHECK_VALUE_TYPE("float_underscores", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_base60", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_no_dot", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_unsigned_exp", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_trailing_dot", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_leading_dot", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("float_tagged_int", ASDF_VALUE_DOUBLE);
    CHECK_VALUE_TYPE("subnormal", ASDF_VALUE_DOUBLE);
    // Not floats (strtod would accept hex_float)
    CHECK_VALUE_TYPE("hex_float", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("dot", ASDF_VALUE_STRING);
    // YAML 1.1 timestamps; see also test_timestamp_types
    CHECK_VALUE_TYPE("timestamp", ASDF_VALUE_TIMESTAMP);
    asdf_close(file);
    return MUNIT_OK;
}


/* Helper for string conversion tests */
#define CHECK_STR_VALUE(key, expected_value) \
    do { \
        const char *__v = NULL; \
        size_t __len = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_true(asdf_value_is_string(__value)); \
        asdf_value_err_t __err = asdf_value_as_string(__value, &__v, &__len); \
        assert_int(__err, ==, ASDF_VALUE_OK); \
        char *__vs = strndup(__v, __len); \
        assert_not_null(__vs); \
        assert_string_equal(__vs, (expected_value)); \
        free(__vs); \
        asdf_value_destroy(__value); \
    } while (0)


#define CHECK_STR_VALUE_MISMATCH(key) \
    do { \
        const char *__v = NULL; \
        size_t __len = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_false(asdf_value_is_string(__value)); \
        asdf_value_err_t __err = asdf_value_as_string(__value, &__v, &__len); \
        assert_int(__err, ==, ASDF_VALUE_ERR_TYPE_MISMATCH); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_as_string) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_STR_VALUE("plain", "string");
    CHECK_STR_VALUE("single_quoted", "string");
    CHECK_STR_VALUE("double_quoted", "string");
    CHECK_STR_VALUE("literal", "literal\nstring\n");
    CHECK_STR_VALUE("folded", "folded string\n");
    CHECK_STR_VALUE_MISMATCH("null");
    CHECK_STR_VALUE_MISMATCH("false");
    CHECK_STR_VALUE_MISMATCH("true");
    CHECK_STR_VALUE_MISMATCH("empty");
    CHECK_STR_VALUE_MISMATCH("int8");
    CHECK_STR_VALUE_MISMATCH("float32");

    asdf_value_t *root = asdf_get_value(file, "");
    assert_not_null(root);

    // Test on something that is not a scalar
    const char *str = NULL;
    size_t len = 0;
    assert_int(asdf_value_as_string(root, &str, &len), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_null(str);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


/* ``_as_string0`` is not very interesting compared to ``_as_string``
 * Should work the same except for returning the string value as a null-terminated copy
 */
MU_TEST(test_asdf_value_as_string0) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    const char *str = NULL;
    asdf_value_t *value = asdf_get_value(file, "plain");
    assert_not_null(value);
    asdf_value_err_t err = asdf_value_as_string0(value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(str);
    assert_string_equal(str, "string");
    asdf_value_destroy(value);

    str = NULL;
    value = asdf_get_value(file, "int8");
    assert_not_null(value);
    err = asdf_value_as_string0(value, &str);
    assert_int(err, ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_null(str);

    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_scalar) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    const char *s = NULL;
    size_t len = 0;
    int8_t i = 0;
    asdf_value_t *value = asdf_get_value(file, "int8");
    assert_not_null(value); \
    assert_true(asdf_value_is_scalar(value));
    asdf_value_err_t err = asdf_value_as_int8(value, &i);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_int(i, ==, -127);
    err = asdf_value_as_scalar(value, &s, &len);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(s);
    assert_int(len, ==, 4);
    assert_memory_equal(len, s, "-127");
    asdf_value_destroy(value);

    // Misc error conditions
    assert_int(asdf_value_as_scalar(NULL, NULL, NULL), ==, ASDF_VALUE_ERR_UNKNOWN);
    value = asdf_value_of_mapping(asdf_mapping_create(file));
    assert_int(asdf_value_as_scalar(value, NULL, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);
    value = asdf_value_of_sequence(asdf_sequence_create(file));
    assert_int(asdf_value_as_scalar(value, NULL, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_scalar0) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    const char *s = NULL;
    int8_t i = 0;
    asdf_value_t *value = asdf_get_value(file, "int8");
    assert_not_null(value); \
    asdf_value_err_t err = asdf_value_as_int8(value, &i);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_int(i, ==, -127);
    err = asdf_value_as_scalar0(value, &s);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(s);
    assert_string_equal(s, "-127");
    asdf_value_destroy(value);

    // Misc error conditions
    assert_int(asdf_value_as_scalar0(NULL, NULL), ==, ASDF_VALUE_ERR_UNKNOWN);
    value = asdf_value_of_mapping(asdf_mapping_create(file));
    assert_int(asdf_value_as_scalar0(value, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);
    value = asdf_value_of_sequence(asdf_sequence_create(file));
    assert_int(asdf_value_as_scalar0(value, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);

    asdf_close(file);
    return MUNIT_OK;
}


/* Helpers for bool conversion test */
#define CHECK_BOOL_VALUE(key, expected_value) \
    do { \
        bool __v = !(expected_value); \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_true(asdf_value_is_bool(__value)); \
        asdf_value_err_t __err = asdf_value_as_bool(__value, &__v); \
        assert_int(__err, ==, ASDF_VALUE_OK); \
        assert_int(__v, ==, (expected_value)); \
        asdf_value_destroy(__value); \
    } while (0)


#define CHECK_BOOL_MISMATCH(key) \
    do { \
        bool __v = false; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_false(asdf_value_is_bool(__value)); \
        asdf_value_err_t __err = asdf_value_as_bool(__value, &__v); \
        assert_int(__err, ==, ASDF_VALUE_ERR_TYPE_MISMATCH); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_as_bool) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_BOOL_VALUE("false", false);
    CHECK_BOOL_VALUE("False", false);
    CHECK_BOOL_VALUE("FALSE", false);
    // Allow 0 to be cast to bool
    CHECK_BOOL_VALUE("false0", false);
    CHECK_BOOL_VALUE("true", true);
    CHECK_BOOL_VALUE("True", true);
    CHECK_BOOL_VALUE("TRUE", true);
    // Allow 1 to be cast to bool
    CHECK_BOOL_VALUE("true1", true);
    CHECK_BOOL_VALUE("yes", true);
    CHECK_BOOL_VALUE("No", false);
    CHECK_BOOL_VALUE("ON", true);
    CHECK_BOOL_VALUE("off", false);
    CHECK_BOOL_MISMATCH("int64");
    CHECK_BOOL_MISMATCH("plain");

    asdf_value_t *root = asdf_get_value(file, "");
    assert_int(asdf_value_as_bool(root, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_bool) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *int_value = asdf_value_of_int8(file, 0);
    assert_true(asdf_value_is_bool(int_value));
    asdf_value_destroy(int_value);

    int_value = asdf_value_of_int8(file, 1);
    assert_true(asdf_value_is_bool(int_value));
    asdf_value_destroy(int_value);

    int_value = asdf_value_of_int8(file, -1);
    assert_false(asdf_value_is_bool(int_value));
    asdf_value_destroy(int_value);

    asdf_value_t *root = asdf_get_value(file, "");
    assert_false(asdf_value_is_bool(root));
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


/* Helpers for null conversion tests */
#define CHECK_NULL_VALUE(key, expected) \
    do { \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        bool __v = !(expected); \
        __v = asdf_value_is_null(__value); \
        assert_int(__v, ==, (expected)); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_is_null) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_NULL_VALUE("null", true);
    CHECK_NULL_VALUE("Null", true);
    CHECK_NULL_VALUE("NULL", true);
    CHECK_NULL_VALUE("empty", true);
    CHECK_NULL_VALUE("plain", false);
    CHECK_NULL_VALUE("false0", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_int) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "");
    assert_not_null(value);
    assert_false(asdf_value_is_int(value));
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


/* Helpers for int conversion tests */
#define CHECK_INT_VALUE(type, key, expected_err, expected_value) \
    do { \
        type##_t __v = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_true(asdf_value_is_int(__value)); \
        asdf_value_err_t __err = asdf_value_as_##type(__value, &__v); \
        assert_int(__err, ==, (expected_err)); \
        type##_t __ve = (expected_value); \
        assert_int(__v, ==, __ve); \
        asdf_value_destroy(__value); \
    } while (0)


#define CHECK_INT_VALUE_MISMATCH(type, key) \
    do { \
        type##_t __v = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_false(asdf_value_is_##type(__value)); \
        asdf_value_err_t __err = asdf_value_as_##type(__value, &__v); \
        assert_int(__err, ==, ASDF_VALUE_ERR_TYPE_MISMATCH); \
        asdf_value_destroy(__value); \
    } while (0)


#define CHECK_VALUE_IS_INT(type, key, expected) \
    do { \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        if (expected) \
            assert_true(asdf_value_is_##type(__value)); \
        else \
            assert_false(asdf_value_is_##type(__value)); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_as_int8) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(int8, "int8", ASDF_VALUE_OK, -127);
    CHECK_INT_VALUE(int8, "uint8", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int8, "int16", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int8, "uint16", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int8, "int32", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int8, "uint32", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int8, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int8, "uint64", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE_MISMATCH(int8, "plain");
    CHECK_INT_VALUE_MISMATCH(int8, "");
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_int8) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(int8, "", false);
    CHECK_VALUE_IS_INT(int8, "int8", true);
    CHECK_VALUE_IS_INT(int8, "int16", false);
    CHECK_VALUE_IS_INT(int8, "uint8", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_int16) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(int16, "int8", ASDF_VALUE_OK, -127);
    CHECK_INT_VALUE(int16, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(int16, "int16", ASDF_VALUE_OK, -32767);
    CHECK_INT_VALUE(int16, "uint16", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int16, "int32", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int16, "uint32", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int16, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int16, "uint64", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE_MISMATCH(int16, "plain");
    CHECK_INT_VALUE_MISMATCH(int16, "");
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_int16) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(int16, "", false);
    CHECK_VALUE_IS_INT(int16, "int8", true);
    CHECK_VALUE_IS_INT(int16, "int16", true);
    CHECK_VALUE_IS_INT(int16, "int32", false);
    CHECK_VALUE_IS_INT(int16, "uint16", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_int32) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(int32, "int8", ASDF_VALUE_OK, -127);
    CHECK_INT_VALUE(int32, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(int32, "int16", ASDF_VALUE_OK, -32767);
    CHECK_INT_VALUE(int32, "uint16", ASDF_VALUE_OK, 65535);
    CHECK_INT_VALUE(int32, "int32", ASDF_VALUE_OK, -2147483647);
    CHECK_INT_VALUE(int32, "uint32", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int32, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(int32, "uint64", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE_MISMATCH(int32, "plain");
    CHECK_INT_VALUE_MISMATCH(int32, "");
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_int32) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(int32, "", false);
    CHECK_VALUE_IS_INT(int32, "int8", true);
    CHECK_VALUE_IS_INT(int32, "int16", true);
    CHECK_VALUE_IS_INT(int32, "int32", true);
    CHECK_VALUE_IS_INT(int32, "int64", false);
    CHECK_VALUE_IS_INT(int32, "uint32", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_int64) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(int64, "int64", ASDF_VALUE_OK, -9223372036854775807LL);
    CHECK_INT_VALUE(int64, "int32", ASDF_VALUE_OK, -2147483647);
    CHECK_INT_VALUE(int64, "int16", ASDF_VALUE_OK, -32767);
    CHECK_INT_VALUE(int64, "int8", ASDF_VALUE_OK, -127);
    CHECK_INT_VALUE(int64, "uint64", ASDF_VALUE_ERR_OVERFLOW, -1);
    CHECK_INT_VALUE(int64, "uint32", ASDF_VALUE_OK, 4294967295);
    CHECK_INT_VALUE(int64, "uint16", ASDF_VALUE_OK, 65535);
    CHECK_INT_VALUE(int64, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(int64, "neg_bin", ASDF_VALUE_OK, -10);
    CHECK_INT_VALUE(int64, "neg_base60", ASDF_VALUE_OK, -90);
    CHECK_INT_VALUE_MISMATCH(int64, "plain");
    CHECK_INT_VALUE_MISMATCH(int64, "");
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_int64) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(int64, "", false);
    CHECK_VALUE_IS_INT(int64, "int8", true);
    CHECK_VALUE_IS_INT(int64, "int16", true);
    CHECK_VALUE_IS_INT(int64, "int32", true);
    CHECK_VALUE_IS_INT(int64, "int64", true);
    CHECK_VALUE_IS_INT(int64, "uint8", true);
    CHECK_VALUE_IS_INT(int64, "uint16", true);
    CHECK_VALUE_IS_INT(int64, "uint32", true);
    CHECK_VALUE_IS_INT(int64, "uint64", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_uint8) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(uint8, "int8", ASDF_VALUE_ERR_OVERFLOW, -127);
    CHECK_INT_VALUE(uint8, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(uint8, "int16", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint8, "uint16", ASDF_VALUE_ERR_OVERFLOW, 255);
    CHECK_INT_VALUE(uint8, "int32", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint8, "uint32", ASDF_VALUE_ERR_OVERFLOW, 255);
    CHECK_INT_VALUE(uint8, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint8, "uint64", ASDF_VALUE_ERR_OVERFLOW, 255);
    CHECK_INT_VALUE_MISMATCH(uint8, "plain");
    CHECK_INT_VALUE_MISMATCH(uint8, "");
    asdf_value_t *int_value = asdf_value_of_uint16(file, 1);
    uint8_t u8 = 0;
    assert_int(asdf_value_as_uint8(int_value, &u8), ==, ASDF_VALUE_OK);
    assert_int(u8, ==, 1);
    asdf_value_destroy(int_value);

    u8 = 0;
    int_value = asdf_value_of_int8(file, 1);
    assert_int(asdf_value_as_uint8(int_value, &u8), ==, ASDF_VALUE_OK);
    assert_int(u8, ==, 1);
    asdf_value_destroy(int_value);

    u8 = 0;
    int_value = asdf_value_of_int16(file, 1);
    assert_int(asdf_value_as_uint8(int_value, &u8), ==, ASDF_VALUE_OK);
    assert_int(u8, ==, 1);
    asdf_value_destroy(int_value);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_uint8) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(uint8, "", false);
    CHECK_VALUE_IS_INT(uint8, "int8", false);
    CHECK_VALUE_IS_INT(uint8, "uint8", true);
    CHECK_VALUE_IS_INT(uint8, "int16", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_uint16) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(uint16, "int8", ASDF_VALUE_ERR_OVERFLOW, -127);
    CHECK_INT_VALUE(uint16, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(uint16, "int16", ASDF_VALUE_ERR_OVERFLOW, -32767);
    CHECK_INT_VALUE(uint16, "uint16", ASDF_VALUE_OK, 65535);
    CHECK_INT_VALUE(uint16, "int32", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint16, "uint32", ASDF_VALUE_ERR_OVERFLOW, 65535);
    CHECK_INT_VALUE(uint16, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint16, "uint64", ASDF_VALUE_ERR_OVERFLOW, 65535);
    CHECK_INT_VALUE_MISMATCH(uint16, "plain");
    CHECK_INT_VALUE_MISMATCH(uint16, "");

    asdf_value_t *int_value = asdf_value_of_uint32(file, 1);
    uint16_t u16 = 0;
    assert_int(asdf_value_as_uint16(int_value, &u16), ==, ASDF_VALUE_OK);
    assert_int(u16, ==, 1);
    asdf_value_destroy(int_value);

    u16 = 0;
    int_value = asdf_value_of_int8(file, 1);
    assert_int(asdf_value_as_uint16(int_value, &u16), ==, ASDF_VALUE_OK);
    assert_int(u16, ==, 1);
    asdf_value_destroy(int_value);

    u16 = 0;
    int_value = asdf_value_of_int32(file, 1);
    assert_int(asdf_value_as_uint16(int_value, &u16), ==, ASDF_VALUE_OK);
    assert_int(u16, ==, 1);
    asdf_value_destroy(int_value);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_uint16) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(uint16, "", false);
    CHECK_VALUE_IS_INT(uint16, "int8", false);
    CHECK_VALUE_IS_INT(uint16, "uint8", true);
    CHECK_VALUE_IS_INT(uint16, "int16", false);
    CHECK_VALUE_IS_INT(uint16, "uint32", false);
    CHECK_VALUE_IS_INT(uint16, "int32", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_uint32) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(uint32, "int8", ASDF_VALUE_ERR_OVERFLOW, -127);
    CHECK_INT_VALUE(uint32, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(uint32, "int16", ASDF_VALUE_ERR_OVERFLOW, -32767);
    CHECK_INT_VALUE(uint32, "uint16", ASDF_VALUE_OK, 65535);
    CHECK_INT_VALUE(uint32, "int32", ASDF_VALUE_ERR_OVERFLOW, -2147483647);
    CHECK_INT_VALUE(uint32, "uint32", ASDF_VALUE_OK, 4294967295);
    CHECK_INT_VALUE(uint32, "int64", ASDF_VALUE_ERR_OVERFLOW, 1);
    CHECK_INT_VALUE(uint32, "uint64", ASDF_VALUE_ERR_OVERFLOW, 4294967295);
    CHECK_INT_VALUE_MISMATCH(uint32, "plain");
    CHECK_INT_VALUE_MISMATCH(uint32, "");

    asdf_value_t *int_value = asdf_value_of_uint64(file, 1);
    uint32_t u32 = 0;
    assert_int(asdf_value_as_uint32(int_value, &u32), ==, ASDF_VALUE_OK);
    assert_int(u32, ==, 1);
    asdf_value_destroy(int_value);

    u32 = 0;
    int_value = asdf_value_of_int8(file, 1);
    assert_int(asdf_value_as_uint32(int_value, &u32), ==, ASDF_VALUE_OK);
    assert_int(u32, ==, 1);
    asdf_value_destroy(int_value);

    u32 = 0;
    int_value = asdf_value_of_int32(file, 1);
    assert_int(asdf_value_as_uint32(int_value, &u32), ==, ASDF_VALUE_OK);
    assert_int(u32, ==, 1);
    asdf_value_destroy(int_value);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_uint32) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(uint32, "", false);
    CHECK_VALUE_IS_INT(uint32, "int8", false);
    CHECK_VALUE_IS_INT(uint32, "uint8", true);
    CHECK_VALUE_IS_INT(uint32, "int16", false);
    CHECK_VALUE_IS_INT(uint32, "uint32", true);
    CHECK_VALUE_IS_INT(uint32, "int32", false);
    CHECK_VALUE_IS_INT(uint32, "uint64", false);
    CHECK_VALUE_IS_INT(uint32, "int64", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_uint64) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(uint64, "int8", ASDF_VALUE_ERR_OVERFLOW, -127);
    CHECK_INT_VALUE(uint64, "uint8", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(uint64, "int16", ASDF_VALUE_ERR_OVERFLOW, -32767);
    CHECK_INT_VALUE(uint64, "uint16", ASDF_VALUE_OK, 65535);
    CHECK_INT_VALUE(uint64, "int32", ASDF_VALUE_ERR_OVERFLOW, -2147483647);
    CHECK_INT_VALUE(uint64, "uint32", ASDF_VALUE_OK, 4294967295);
    CHECK_INT_VALUE(uint64, "int64", ASDF_VALUE_ERR_OVERFLOW, -9223372036854775807LL);
    CHECK_INT_VALUE(uint64, "uint64", ASDF_VALUE_OK, 18446744073709551615ULL);
    CHECK_INT_VALUE(uint64, "bin", ASDF_VALUE_OK, 10);
    CHECK_INT_VALUE(uint64, "oct", ASDF_VALUE_OK, 15);
    CHECK_INT_VALUE(uint64, "hex", ASDF_VALUE_OK, 255);
    CHECK_INT_VALUE(uint64, "int_underscores", ASDF_VALUE_OK, 1000000);
    CHECK_INT_VALUE(uint64, "base60", ASDF_VALUE_OK, 685230);
    CHECK_INT_VALUE_MISMATCH(uint64, "plain");
    CHECK_INT_VALUE_MISMATCH(uint64, "");

    asdf_value_t *int_value = asdf_value_of_int8(file, 1);
    uint64_t u64 = 0;
    assert_int(asdf_value_as_uint64(int_value, &u64), ==, ASDF_VALUE_OK);
    assert_int(u64, ==, 1);
    asdf_value_destroy(int_value);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_uint64) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_IS_INT(uint64, "", false);
    CHECK_VALUE_IS_INT(uint64, "int8", false);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_uint64_on_bigint) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "bigint");
    assert_not_null(value);
    uint64_t v = 0;
    asdf_value_err_t err = asdf_value_as_uint64(value, &v);
    assert_int(err, ==, ASDF_VALUE_ERR_OVERFLOW);
    assert_false(asdf_value_is_int(value));
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


#define CHECK_FLOAT_VALUE(type, key, expected_err, expected_value) \
    do { \
        type __v = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        asdf_value_err_t __err = asdf_value_as_##type(__value, &__v); \
        assert_int(__err, ==, (expected_err)); \
        type __ve = (expected_value); \
        assert_##type(__v, ==, __ve); \
        asdf_value_destroy(__value); \
    } while (0)


#define CHECK_FLOAT_VALUE_MISMATCH(type, key) \
    do { \
        type __v = 0; \
        asdf_value_t *__value = asdf_get_value(file, (key)); \
        assert_not_null(__value); \
        assert_false(asdf_value_is_##type(__value)); \
        asdf_value_err_t __err = asdf_value_as_##type(__value, &__v); \
        assert_##type(__err, ==, ASDF_VALUE_ERR_TYPE_MISMATCH); \
        asdf_value_destroy(__value); \
    } while (0)


MU_TEST(test_asdf_value_as_float) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_FLOAT_VALUE(float, "float32", ASDF_VALUE_OK, 0.15625);
    CHECK_FLOAT_VALUE(float, "float64", ASDF_VALUE_OK, 1.000000059604644775390625);
    CHECK_FLOAT_VALUE(float, "inf", ASDF_VALUE_OK, INFINITY);
    CHECK_FLOAT_VALUE(float, "pos_inf", ASDF_VALUE_OK, INFINITY);
    CHECK_FLOAT_VALUE(float, "neg_INF", ASDF_VALUE_OK, -INFINITY);
    CHECK_FLOAT_VALUE_MISMATCH(float, "plain");
    CHECK_FLOAT_VALUE_MISMATCH(float, "");
    CHECK_FLOAT_VALUE_MISMATCH(float, "bad_inf");
    float out = 0.0F;
    assert_int(asdf_get_float(file, "NaN", &out), ==, ASDF_VALUE_OK);
    assert_true(isnan(out));
    asdf_value_t *float_val = asdf_value_of_float(file, 1.0F);
    assert_int(asdf_value_as_float(float_val, &out), ==, ASDF_VALUE_OK);
    assert_float(out, ==, 1.0F);
    asdf_value_destroy(float_val);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_is_float) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    assert_false(asdf_is_float(file, ""));
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_double) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_FLOAT_VALUE(double, "float32", ASDF_VALUE_OK, 0.15625);
    CHECK_FLOAT_VALUE(double, "float64", ASDF_VALUE_OK, 1.000000059604644775390625);
    CHECK_FLOAT_VALUE(double, "Inf", ASDF_VALUE_OK, INFINITY);
    CHECK_FLOAT_VALUE(double, "INF", ASDF_VALUE_OK, INFINITY);
    CHECK_FLOAT_VALUE(double, "neg_inf", ASDF_VALUE_OK, -INFINITY);
    CHECK_FLOAT_VALUE(double, "neg_Inf", ASDF_VALUE_OK, -INFINITY);
    CHECK_FLOAT_VALUE(double, "float_underscores", ASDF_VALUE_OK, 1000.5);
    CHECK_FLOAT_VALUE(double, "float_base60", ASDF_VALUE_OK, 90.5);
    CHECK_FLOAT_VALUE(double, "float_no_dot", ASDF_VALUE_OK, 1e-08);
    CHECK_FLOAT_VALUE(double, "float_unsigned_exp", ASDF_VALUE_OK, 1e8);
    CHECK_FLOAT_VALUE(double, "float_trailing_dot", ASDF_VALUE_OK, 1.0);
    CHECK_FLOAT_VALUE(double, "float_leading_dot", ASDF_VALUE_OK, -0.5);
    CHECK_FLOAT_VALUE(double, "float_tagged_int", ASDF_VALUE_OK, 1.0);
    // Underflow is not an error; the result is the nearest subnormal
    CHECK_FLOAT_VALUE(double, "subnormal", ASDF_VALUE_OK, 4.9406564584124654e-324);
    CHECK_FLOAT_VALUE_MISMATCH(double, "plain");
    CHECK_FLOAT_VALUE_MISMATCH(double, "");
    CHECK_FLOAT_VALUE_MISMATCH(double, "neg_nan");
    CHECK_FLOAT_VALUE_MISMATCH(double, "bare_inf");
    CHECK_FLOAT_VALUE_MISMATCH(double, "bare_nan");
    CHECK_FLOAT_VALUE_MISMATCH(double, "hex_float");
    CHECK_FLOAT_VALUE_MISMATCH(double, "dot");

    double out = 0.0;
    assert_int(asdf_get_double(file, "nan", &out), ==, ASDF_VALUE_OK);
    assert_true(isnan(out));
    assert_int(asdf_get_double(file, "NAN", &out), ==, ASDF_VALUE_OK);
    assert_true(isnan(out));

    asdf_value_t *float_val = asdf_value_of_float(file, 1.0F);
    assert_int(asdf_value_as_double(float_val, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 1.0);
    asdf_value_destroy(float_val);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_double_from_int) {
    /* Integer-typed values should be coercible to double */
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    double out = 0.0;
    asdf_value_t *v;

    v = asdf_value_of_int8(file, 42);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 42.0);
    asdf_value_destroy(v);

    v = asdf_value_of_int16(file, -1000);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, -1000.0);
    asdf_value_destroy(v);

    v = asdf_value_of_int32(file, 100000);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 100000.0);
    asdf_value_destroy(v);

    v = asdf_value_of_int64(file, -1);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, -1.0);
    asdf_value_destroy(v);

    v = asdf_value_of_uint8(file, 255);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 255.0);
    asdf_value_destroy(v);

    v = asdf_value_of_uint16(file, 1000);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 1000.0);
    asdf_value_destroy(v);

    v = asdf_value_of_uint32(file, 1);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 1.0);
    asdf_value_destroy(v);

    v = asdf_value_of_uint64(file, 0);
    assert_int(asdf_value_as_double(v, &out), ==, ASDF_VALUE_OK);
    assert_double(out, ==, 0.0);
    asdf_value_destroy(v);

    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_type) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    asdf_value_t *value = asdf_get_value(file, "plain");
    asdf_value_t *clone = NULL;
    const char *str = NULL;
    assert_int(asdf_value_as_type(value, ASDF_VALUE_UNKNOWN, (void *)&clone), ==, ASDF_VALUE_OK);
    assert_not_null(clone);
    asdf_value_destroy(clone);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_SEQUENCE, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_MAPPING, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_SCALAR, (void *)&str), ==, ASDF_VALUE_OK);
    assert_string_equal(str, "string");
    str = NULL;
    assert_int(asdf_value_as_type(value, ASDF_VALUE_STRING, (void *)&str), ==, ASDF_VALUE_OK);
    assert_string_equal(str, "string");
    str = NULL;
    assert_int(asdf_value_as_type(value, ASDF_VALUE_BOOL, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_NULL, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_INT8, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_INT16, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_INT32, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_INT64, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_UINT8, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_UINT16, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_UINT32, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_UINT64, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_FLOAT, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_DOUBLE, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, ASDF_VALUE_EXTENSION, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_value_as_type(value, -2, NULL), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);

    // Special case of null
    value = asdf_get_value(file, "null");
    assert_int(asdf_value_as_type(value, ASDF_VALUE_NULL, NULL), ==, ASDF_VALUE_OK);
    asdf_value_destroy(value);

    asdf_close(file);
    return MUNIT_OK;
}



MU_TEST(test_asdf_value_is_type) {
    const char *path = get_fixture_file_path("scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    asdf_value_t *value = asdf_get_value(file, "plain");
    assert_false(asdf_value_is_type(value, -2));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_UNKNOWN));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_SEQUENCE));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_MAPPING));
    assert_true(asdf_value_is_type(value, ASDF_VALUE_SCALAR));
    assert_true(asdf_value_is_type(value, ASDF_VALUE_STRING));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_BOOL));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_NULL));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_INT8));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_INT16));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_INT32));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_INT64));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_UINT8));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_UINT16));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_UINT32));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_UINT64));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_FLOAT));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_DOUBLE));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_EXTENSION));
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_of_mapping) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_mapping_t *mapping = asdf_mapping_create(file);
    assert_not_null(mapping);
    asdf_value_t *value = asdf_value_of_mapping(mapping);
    assert_int(asdf_set_value(file, "mapping", value), ==, ASDF_VALUE_OK);
    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    mapping = NULL;
    asdf_get_mapping(file, "mapping", &mapping);
    assert_not_null(mapping);
    assert_int(asdf_mapping_size(mapping), ==, 0);
    asdf_mapping_destroy(mapping);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_of_sequence) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_sequence_t *sequence = asdf_sequence_create(file);
    assert_not_null(sequence);
    asdf_value_t *value = asdf_value_of_sequence(sequence);
    assert_int(asdf_set_value(file, "sequence", value), ==, ASDF_VALUE_OK);
    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    file = asdf_open(path, "r");
    sequence = NULL;
    asdf_get_sequence(file, "sequence", &sequence);
    assert_not_null(sequence);
    assert_int(asdf_sequence_size(sequence), ==, 0);
    asdf_sequence_destroy(sequence);
    asdf_close(file);
    return MUNIT_OK;
}


/* Timestamps written to scalars-out.asdf; the same as in test-file.c */
#define TS_UTC { 1008385183, 100000000, 0, 0 }
#define TS_OFFSET { 1008385183, 100000000, ASDF_UTC_OFFSET(-5, 0), 0 }
#define TS_OFFSET_MINUTES { 1008385183, 0, ASDF_UTC_OFFSET(5, 30), 0 }
#define TS_NO_TZ { 1008385183, 1, 0, ASDF_TIMESTAMP_NO_TZ }
#define TS_DATE { 1039824000, 0, 0, ASDF_TIMESTAMP_DATE_ONLY }
#define TS_EPOCH { 0, 0, 0, 0 }
#define TS_PRE_EPOCH { -1, 500000000, 0, 0 }


#define CHECK_TIMESTAMP(key, ...) \
    do { \
        const asdf_timestamp_t __expected = __VA_ARGS__; \
        asdf_timestamp_t __ts = {0}; \
        assert_true(asdf_is_timestamp(file, (key))); \
        assert_int(asdf_get_timestamp(file, (key), &__ts), ==, ASDF_VALUE_OK); \
        assert_int64(__ts.seconds, ==, __expected.seconds); \
        assert_int32(__ts.nanoseconds, ==, __expected.nanoseconds); \
        assert_int32(__ts.utc_offset, ==, __expected.utc_offset); \
        assert_uint32(__ts.flags, ==, __expected.flags); \
    } while (0)


#define CHECK_SET_VALUE_OF_TYPE(type, val) do { \
    value = asdf_value_of_##type(file, (val)); \
    assert_not_null(value); \
    assert_int(asdf_set_value(file, #type, value), ==, ASDF_VALUE_OK); \
} while (0)


#define SET_VALUE_OF_TYPE(type, key, val) \
    do { \
        value = asdf_value_of_##type(file, (val)); \
        assert_not_null(value); \
        assert_int(asdf_set_value(file, (key), value), ==, ASDF_VALUE_OK); \
    } while (0)


MU_TEST(test_asdf_value_of_type) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    asdf_value_t *value = asdf_value_of_string(file, "string", 6);
    assert_not_null(value);
    assert_int(asdf_set_value(file, "string", value), ==, ASDF_VALUE_OK);

    CHECK_SET_VALUE_OF_TYPE(string0, "string0");

    value = asdf_value_of_null(file);
    assert_not_null(value);
    assert_int(asdf_set_value(file, "null", value), ==, ASDF_VALUE_OK);

    value = asdf_value_of_bool(file, false);
    assert_not_null(value);
    assert_int(asdf_set_value(file, "false", value), ==, ASDF_VALUE_OK);

    value = asdf_value_of_bool(file, true);
    assert_not_null(value);
    assert_int(asdf_set_value(file, "true", value), ==, ASDF_VALUE_OK);

    CHECK_SET_VALUE_OF_TYPE(int8, INT8_MIN);
    CHECK_SET_VALUE_OF_TYPE(int16, INT16_MIN);
    CHECK_SET_VALUE_OF_TYPE(int32, INT32_MIN);
    CHECK_SET_VALUE_OF_TYPE(int64, INT64_MIN);
    CHECK_SET_VALUE_OF_TYPE(uint8, UINT8_MAX);
    CHECK_SET_VALUE_OF_TYPE(uint16, UINT16_MAX);
    CHECK_SET_VALUE_OF_TYPE(uint32, UINT32_MAX);
    CHECK_SET_VALUE_OF_TYPE(uint64, UINT64_MAX);
    CHECK_SET_VALUE_OF_TYPE(float, FLT_MAX);
    CHECK_SET_VALUE_OF_TYPE(double, DBL_MAX);
    // Floats are emitted as valid YAML 1.1 floats in shortest round-trip form
    SET_VALUE_OF_TYPE(double, "double_1e_8", 1e-8);
    SET_VALUE_OF_TYPE(double, "double_2e_8", 2e-8);
    SET_VALUE_OF_TYPE(double, "double_1_5e_8", 1.5e-8);
    SET_VALUE_OF_TYPE(double, "double_0_1", 0.1);
    SET_VALUE_OF_TYPE(double, "double_1", 1.0);
    SET_VALUE_OF_TYPE(double, "double_100", 100.0);
    SET_VALUE_OF_TYPE(double, "double_neg_zero", -0.0);
    SET_VALUE_OF_TYPE(double, "double_1e15", 1e15);
    SET_VALUE_OF_TYPE(double, "double_1e16", 1e16);
    SET_VALUE_OF_TYPE(double, "double_1e_4", 1e-4);
    SET_VALUE_OF_TYPE(double, "double_1e_5", 1e-5);
    SET_VALUE_OF_TYPE(double, "double_min", 5e-324);
    SET_VALUE_OF_TYPE(double, "double_neg_inf", -INFINITY);
    SET_VALUE_OF_TYPE(double, "double_nan", NAN);
    SET_VALUE_OF_TYPE(float, "float_0_1", 0.1F);
    SET_VALUE_OF_TYPE(float, "float_1e_8", 1e-8F);
    SET_VALUE_OF_TYPE(float, "float_2_24", 16777216.0F);
    // Strings that would otherwise resolve as non-strings must be quoted,
    // both as values and as keys
    SET_VALUE_OF_TYPE(string0, "str_yes", "yes");
    SET_VALUE_OF_TYPE(string0, "str_Off", "Off");
    SET_VALUE_OF_TYPE(string0, "str_n", "n");
    SET_VALUE_OF_TYPE(string0, "str_empty", "");
    SET_VALUE_OF_TYPE(string0, "str_tilde", "~");
    SET_VALUE_OF_TYPE(string0, "str_null", "null");
    SET_VALUE_OF_TYPE(string0, "str_int", "123");
    SET_VALUE_OF_TYPE(string0, "str_float_no_dot", "1e-08");
    SET_VALUE_OF_TYPE(string0, "str_yaml12_oct", "0o17");
    SET_VALUE_OF_TYPE(string0, "str_base60", "1:30");
    SET_VALUE_OF_TYPE(string0, "str_inf", ".inf");
    SET_VALUE_OF_TYPE(string0, "str_timestamp", "2001-12-14");
    SET_VALUE_OF_TYPE(string0, "str_merge", "<<");
    SET_VALUE_OF_TYPE(string0, "str_version", "1.2.3");
    SET_VALUE_OF_TYPE(string0, "str_no_way", "no way");
    SET_VALUE_OF_TYPE(timestamp, "ts_utc", &(asdf_timestamp_t)TS_UTC);
    SET_VALUE_OF_TYPE(timestamp, "ts_offset", &(asdf_timestamp_t)TS_OFFSET);
    SET_VALUE_OF_TYPE(timestamp, "ts_offset_minutes", &(asdf_timestamp_t)TS_OFFSET_MINUTES);
    SET_VALUE_OF_TYPE(timestamp, "ts_no_tz", &(asdf_timestamp_t)TS_NO_TZ);
    SET_VALUE_OF_TYPE(timestamp, "ts_date", &(asdf_timestamp_t)TS_DATE);
    SET_VALUE_OF_TYPE(timestamp, "ts_epoch", &(asdf_timestamp_t)TS_EPOCH);
    SET_VALUE_OF_TYPE(timestamp, "ts_pre_epoch", &(asdf_timestamp_t)TS_PRE_EPOCH);
    SET_VALUE_OF_TYPE(int8, "on", 1);
    asdf_library_set_version(file, "0.0.0");
    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    const char *fixture_path = get_fixture_file_path("scalars-out.asdf");
    assert_true(compare_files(path, fixture_path));
    return MUNIT_OK;
}


/**
 * Test that scalars explicitly tagged as !!str as interpreted as strings
 */
MU_TEST(test_value_tagged_strings) {
    const char *path = get_fixture_file_path("tagged-scalars.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_STR_VALUE("string", "string");
    CHECK_STR_VALUE("bool_string", "true");
    CHECK_STR_VALUE("null_string", "null");
    CHECK_STR_VALUE("int_string", "1");
    CHECK_STR_VALUE("float_string", "1.0");
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_mapping_create) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(path, "w");
    assert_not_null(file);
    asdf_mapping_t *mapping = asdf_mapping_create(file);
    assert_not_null(mapping);
    asdf_mapping_destroy(mapping);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_iter_destroy_null) {
    asdf_mapping_iter_destroy(NULL);
    asdf_sequence_iter_destroy(NULL);
    asdf_container_iter_destroy(NULL);
    asdf_find_iter_destroy(NULL);
    return MUNIT_OK;
}


MU_TEST(test_asdf_mapping_iter) {
    const char *path = get_fixture_file_path("value-types.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_mapping_t *mapping = NULL;
    asdf_value_err_t err = asdf_get_mapping(file, "mapping", &mapping);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_size(mapping), ==, 2);
    asdf_mapping_iter_t *iter = asdf_mapping_iter_init(mapping);

    assert_true(asdf_mapping_iter_next(&iter));
    assert_not_null(iter->key);
    assert_string_equal(iter->key, "foo");
    assert_not_null(iter->value);
    const char *s = NULL;
    assert_int(asdf_value_as_string0(iter->value, &s), ==, ASDF_VALUE_OK);
    assert_string_equal(s, "foo");

    assert_true(asdf_mapping_iter_next(&iter));
    assert_not_null(iter->key);
    assert_string_equal(iter->key, "bar");
    assert_not_null(iter->value);
    s = NULL;
    assert_int(asdf_value_as_string0(iter->value, &s), ==, ASDF_VALUE_OK);
    assert_string_equal(s, "bar");

    assert_false(asdf_mapping_iter_next(&iter));
    assert_null(iter);
    asdf_mapping_destroy(mapping);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_mapping_get) {
    const char *path = get_fixture_file_path("value-types.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_mapping_t *mapping = NULL;
    asdf_value_err_t err = asdf_get_mapping(file, "mapping", &mapping);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(mapping);
    asdf_value_t *foo = asdf_mapping_get(mapping, "foo");
    assert_not_null(foo);
    assert_true(asdf_value_is_string(foo));
    const char *s = NULL;
    assert_int(asdf_value_as_string0(foo, &s), ==, ASDF_VALUE_OK);
    assert_not_null(s);
    assert_string_equal(s, "foo");
    asdf_value_destroy(foo);

    asdf_value_t *bar = asdf_mapping_get(mapping, "bar");
    assert_not_null(bar);
    assert_true(asdf_value_is_string(bar));
    assert_int(asdf_value_as_string0(bar, &s), ==, ASDF_VALUE_OK);
    assert_not_null(s);
    assert_string_equal(s, "bar");
    asdf_value_destroy(bar);

    asdf_value_t *null = asdf_mapping_get(mapping, "does-not-exist");
    assert_null(null);

    asdf_mapping_destroy(mapping);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_mapping_pop) {
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_mapping_t *mapping = asdf_mapping_create(file);
    assert_int(asdf_mapping_set_string0(mapping, "a", "a"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "b", "b"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "c", "c"), ==, ASDF_VALUE_OK);
    assert_int(asdf_set_mapping(file, "mapping", mapping), ==, ASDF_VALUE_OK);
    void *buf = NULL;
    size_t size = 0;
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, size);
    assert_not_null(file);
    mapping = NULL;
    assert_int(asdf_get_mapping(file, "mapping", &mapping), ==, ASDF_VALUE_OK);
    assert_not_null(mapping);
    assert_int(asdf_mapping_size(mapping), ==, 3);
    asdf_value_t *value = asdf_mapping_pop(mapping, "b");
    const char *str_val = NULL;
    assert_int(asdf_value_as_string0(value, &str_val), ==, ASDF_VALUE_OK);
    assert_string_equal(str_val, "b");
    assert_int(asdf_mapping_size(mapping), ==, 2);
    asdf_value_destroy(value);
    asdf_mapping_destroy(mapping);

    // Write the file out once more and check that the mapping is modified
    memset(buf, 0, size);
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, size);
    assert_not_null(file);
    assert_int(asdf_get_mapping(file, "mapping", &mapping), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_size(mapping), ==, 2);
    asdf_mapping_destroy(mapping);
    asdf_close(file);

    free(buf);
    return MUNIT_OK;
}


/** Test basic mapping setters */
MU_TEST(test_asdf_mapping_set_scalars) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_mapping_t *mapping = asdf_mapping_create(file);
    assert_not_null(mapping);
    assert_int(asdf_mapping_set_string(mapping, "string", "string", 6), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "string0", "string0"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_null(mapping, "null"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_bool(mapping, "false", false), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_bool(mapping, "true", true), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_int8(mapping, "int8", INT8_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_int16(mapping, "int16", INT16_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_int32(mapping, "int32", INT32_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_int64(mapping, "int64", INT64_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_uint8(mapping, "uint8", UINT8_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_uint16(mapping, "uint16", UINT16_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_uint32(mapping, "uint32", UINT32_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_uint64(mapping, "uint64", UINT64_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_float(mapping, "float", FLT_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double", DBL_MAX), ==, ASDF_VALUE_OK);
    // Floats are emitted as valid YAML 1.1 floats in shortest round-trip form
    assert_int(asdf_mapping_set_double(mapping, "double_1e_8", 1e-8), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_2e_8", 2e-8), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1_5e_8", 1.5e-8), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_0_1", 0.1), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1", 1.0), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_100", 100.0), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_neg_zero", -0.0), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1e15", 1e15), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1e16", 1e16), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1e_4", 1e-4), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_1e_5", 1e-5), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_min", 5e-324), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_neg_inf", -INFINITY), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_double(mapping, "double_nan", NAN), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_float(mapping, "float_0_1", 0.1F), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_float(mapping, "float_1e_8", 1e-8F), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_float(mapping, "float_2_24", 16777216.0F), ==, ASDF_VALUE_OK);
    // Strings that would otherwise resolve as non-strings must be quoted,
    // both as values and as keys
    assert_int(asdf_mapping_set_string0(mapping, "str_yes", "yes"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_Off", "Off"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_n", "n"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_empty", ""), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_tilde", "~"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_null", "null"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_int", "123"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_float_no_dot", "1e-08"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_yaml12_oct", "0o17"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_base60", "1:30"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_inf", ".inf"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_timestamp", "2001-12-14"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_merge", "<<"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_version", "1.2.3"), ==, ASDF_VALUE_OK);
    assert_int(asdf_mapping_set_string0(mapping, "str_no_way", "no way"), ==, ASDF_VALUE_OK);

#define CHECK_SET_TS(key, value) \
    assert_int(asdf_mapping_set_timestamp( \
        mapping, (key), &(asdf_timestamp_t)value), ==, ASDF_VALUE_OK)

    CHECK_SET_TS("ts_utc", TS_UTC);
    CHECK_SET_TS("ts_offset", TS_OFFSET);
    CHECK_SET_TS("ts_offset_minutes", TS_OFFSET_MINUTES);
    CHECK_SET_TS("ts_no_tz", TS_NO_TZ);
    CHECK_SET_TS("ts_date", TS_DATE);
    CHECK_SET_TS("ts_epoch", TS_EPOCH);
    CHECK_SET_TS("ts_pre_epoch", TS_PRE_EPOCH);
    assert_int(asdf_mapping_set_int8(mapping, "on", 1), ==, ASDF_VALUE_OK);

    // Assign the mapping as the root
    assert_int(asdf_set_mapping(file, "", mapping), ==, ASDF_VALUE_OK);
    asdf_library_set_version(file, "0.0.0");
    assert_int(asdf_write_to(file, path), ==, 0);
    asdf_close(file);

    const char *fixture_path = get_fixture_file_path("scalars-out.asdf");
    assert_true(compare_files(path, fixture_path));
    return MUNIT_OK;
}


MU_TEST(test_asdf_mapping_set_overwrite) {
    const char *path = get_fixture_file_path("255.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *software_val = asdf_get_value(file, "/asdf_library");
    assert_not_null(software_val);
    asdf_software_t *software = NULL;
    assert_int(asdf_value_as_software(software_val, &software), ==, ASDF_VALUE_OK);
    // Current version of this file is written by Python's asdf module
    assert_string_equal(software->name, "asdf");
    // Let's overwrite it; casting it as a mapping
    asdf_mapping_t *software_map = (asdf_mapping_t *)software_val;
    assert_int(asdf_mapping_set_string0(software_map, "name", "libasdf"), ==, ASDF_VALUE_OK);
    asdf_software_destroy(software);
    asdf_value_destroy(software_val);

    void *buf = NULL;
    size_t size = 0;
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, size);
    assert_not_null(file);
    const char *name = NULL;
    assert_int(asdf_get_string0(file, "/asdf_library/name", &name), ==, ASDF_VALUE_OK);
    assert_string_equal(name, "libasdf");
    asdf_close(file);
    free(buf);
    return MUNIT_OK;
}


#define CHECK_ASDF_SEQUENCE_GET_INT_TYPE(idx, type, expected) do { \
    value = asdf_sequence_get(sequence, (idx)); \
    assert_not_null(value); \
    type##_t _val = 0; \
    assert_int(asdf_value_as_##type(value, &_val), ==, ASDF_VALUE_OK); \
    assert_##type(_val, ==, (expected)); \
    asdf_value_destroy(value); \
} while (0)


MU_TEST(test_asdf_sequence_append) {
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_sequence_t *sequence = asdf_sequence_create(file);
    assert_not_null(sequence);
    assert_int(asdf_sequence_append_string(sequence, "string", 6), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_string(NULL, "string", 6), ==, ASDF_VALUE_ERR_UNKNOWN);
    assert_int(asdf_sequence_append_string0(sequence, "string0"), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_string0(NULL, "string0"), ==, ASDF_VALUE_ERR_UNKNOWN);
    assert_int(asdf_sequence_append_bool(sequence, false), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_bool(sequence, true), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_null(NULL), ==, ASDF_VALUE_ERR_UNKNOWN);
    assert_int(asdf_sequence_append_null(sequence), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_int8(sequence, INT8_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_int16(sequence, INT16_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_int32(sequence, INT32_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_int64(sequence, INT64_MIN), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_uint8(sequence, UINT8_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_uint16(sequence, UINT16_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_uint32(sequence, UINT32_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_uint64(sequence, UINT64_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_float(sequence, FLT_MAX), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_double(sequence, DBL_MAX), ==, ASDF_VALUE_OK);

    asdf_sequence_t *sequence_val = asdf_sequence_create(file);
    assert_not_null(sequence_val);
    asdf_mapping_t *mapping_val = asdf_mapping_create(file);
    assert_not_null(mapping_val);
    assert_int(asdf_sequence_append_sequence(sequence, sequence_val), ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_append_mapping(sequence, mapping_val), ==, ASDF_VALUE_OK);

    assert_int(asdf_set_sequence(file, "sequence", sequence), ==, ASDF_VALUE_OK);
    void *buf = NULL;
    size_t buf_size = 0;
    assert_int(asdf_write_to(file, &buf, &buf_size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, buf_size);
    sequence = NULL;
    assert_not_null(file);
    assert_int(asdf_get_sequence(file, "sequence", &sequence), ==, ASDF_VALUE_OK);
    assert_not_null(sequence);
    assert_int(asdf_sequence_size(sequence), ==, 17);

    asdf_value_t *value = asdf_sequence_get(sequence, 0);
    assert_not_null(value);
    const char *str = NULL;
    size_t len = 0;
    assert_int(asdf_value_as_string(value, &str, &len), ==, ASDF_VALUE_OK);
    assert_memory_equal(strlen("string"), str, "string");
    asdf_value_destroy(value);

    value = asdf_sequence_get(sequence, 1);
    assert_not_null(value);
    assert_int(asdf_value_as_string0(value, &str), ==, ASDF_VALUE_OK);
    assert_string_equal(str, "string0");
    asdf_value_destroy(value);

    bool bool_val = true;
    value = asdf_sequence_get(sequence, 2);
    assert_not_null(value);
    assert_int(asdf_value_as_bool(value, &bool_val), ==, ASDF_VALUE_OK);
    assert_false(bool_val);
    asdf_value_destroy(value);

    value = asdf_sequence_get(sequence, 3);
    assert_not_null(value);
    assert_int(asdf_value_as_bool(value, &bool_val), ==, ASDF_VALUE_OK);
    assert_true(bool_val);
    asdf_value_destroy(value);

    value = asdf_sequence_get(sequence, 4);
    assert_true(asdf_value_is_null(value));
    asdf_value_destroy(value);

    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(5, int8, INT8_MIN);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(6, int16, INT16_MIN);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(7, int32, INT32_MIN);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(8, int64, INT64_MIN);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(9, uint8, UINT8_MAX);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(10, uint16, UINT16_MAX);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(11, uint32, UINT32_MAX);
    CHECK_ASDF_SEQUENCE_GET_INT_TYPE(12, uint64, UINT64_MAX);

    float float_val = 0.0F;
    value = asdf_sequence_get(sequence, 13);
    assert_not_null(value);
    assert_int(asdf_value_as_float(value, &float_val), ==, ASDF_VALUE_OK);
    assert_double_equal(float_val, FLT_MAX, 9);
    asdf_value_destroy(value);

    double double_val = 0.0;
    value = asdf_sequence_get(sequence, 14);
    assert_not_null(value);
    assert_int(asdf_value_as_double(value, &double_val), ==, ASDF_VALUE_OK);
    assert_double_equal(double_val, DBL_MAX, 9);
    asdf_value_destroy(value);

    sequence_val = NULL;
    value = asdf_sequence_get(sequence, 15);
    assert_int(asdf_value_as_sequence(value, &sequence_val), ==, ASDF_VALUE_OK);
    assert_not_null(sequence_val);
    assert_int(asdf_sequence_size(sequence_val), ==, 0);
    asdf_sequence_destroy(sequence_val);

    mapping_val = NULL;
    value = asdf_sequence_get(sequence, 16);
    assert_int(asdf_value_as_mapping(value, &mapping_val), ==, ASDF_VALUE_OK);
    assert_not_null(mapping_val);
    assert_int(asdf_mapping_size(mapping_val), ==, 0);
    asdf_mapping_destroy(mapping_val);

    asdf_sequence_destroy(sequence);
    asdf_close(file);
    free(buf);
    return MUNIT_OK;
}


MU_TEST(test_asdf_sequence_create) {
    const char *path = get_temp_file_path(fixture->tempfile_prefix, ".asdf");
    asdf_file_t *file = asdf_open(path, "w");
    assert_not_null(file);
    asdf_sequence_t *sequence = asdf_sequence_create(file);
    assert_not_null(sequence);
    asdf_sequence_destroy(sequence);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_sequence_iter) {
    const char *path = get_fixture_file_path("value-types.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_sequence_t *sequence = NULL;
    asdf_value_err_t err = asdf_get_sequence(file, "sequence", &sequence);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_int(asdf_sequence_size(sequence), ==, 2);
    asdf_sequence_iter_t *iter = asdf_sequence_iter_init(sequence);

    int8_t i8 = -1;
    assert_true(asdf_sequence_iter_next(&iter));
    assert_not_null(iter->value);
    assert_int(asdf_value_as_int8(iter->value, &i8), ==, ASDF_VALUE_OK);
    assert_int(i8, ==, 0);

    assert_true(asdf_sequence_iter_next(&iter));
    assert_not_null(iter->value);
    assert_int(asdf_value_as_int8(iter->value, &i8), ==, ASDF_VALUE_OK);
    assert_int(i8, ==, 1);

    assert_false(asdf_sequence_iter_next(&iter));
    assert_null(iter);
    asdf_sequence_destroy(sequence);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_sequence_get) {
    const char *path = get_fixture_file_path("value-types.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_sequence_t *sequence = NULL;
    asdf_value_err_t err = asdf_get_sequence(file, "sequence", &sequence);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_not_null(sequence);

    asdf_value_t *first = asdf_sequence_get(sequence, 0);
    assert_not_null(first);
    assert_true(asdf_value_is_int(first));
    int8_t i8 = -1;
    assert_int(asdf_value_as_int8(first, &i8), ==, ASDF_VALUE_OK);
    assert_int(i8, ==, 0);
    asdf_value_destroy(first);

    asdf_value_t *second = asdf_sequence_get(sequence, 1);
    assert_not_null(second);
    assert_true(asdf_value_is_int(second));
    assert_int(asdf_value_as_int8(second, &i8), ==, ASDF_VALUE_OK);
    assert_int(i8, ==, 1);
    asdf_value_destroy(second);

    /* TODO: When memory allocation is improved for asdf_value_t, it might be that this returns
     * a pointer to the same asdf_value_t at the same address as the previous lookup; TBD */
    asdf_value_t *last = asdf_sequence_get(sequence, -1);
    assert_not_null(last);
    assert_true(asdf_value_is_int(last));
    assert_int(asdf_value_as_int8(last, &i8), ==, ASDF_VALUE_OK);
    assert_int(i8, ==, 1);
    asdf_value_destroy(last);

    asdf_value_t *third = asdf_sequence_get(sequence, 2);
    assert_null(third);

    asdf_sequence_destroy(sequence);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_sequence_pop) {
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    asdf_sequence_t *sequence = asdf_sequence_create(file);

    for (int idx = 0; idx < 4; idx++)
        assert_int(asdf_sequence_append_int8(sequence, idx), ==, ASDF_VALUE_OK);

    assert_int(asdf_set_sequence(file, "sequence", sequence), ==, ASDF_VALUE_OK);
    void *buf = NULL;
    size_t size = 0;
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, size);
    assert_not_null(file);
    sequence = NULL;
    assert_int(asdf_get_sequence(file, "sequence", &sequence), ==, ASDF_VALUE_OK);
    assert_not_null(sequence);
    assert_int(asdf_sequence_size(sequence), ==, 4);
    asdf_value_t *value = asdf_sequence_pop(sequence, -1);
    int8_t int_value = 0;
    assert_int(asdf_value_as_int8(value, &int_value), ==, ASDF_VALUE_OK);
    assert_int(int_value, ==, 3);
    assert_int(asdf_sequence_size(sequence), ==, 3);
    asdf_value_destroy(value);
    value = asdf_sequence_pop(sequence, 1);
    assert_int(asdf_value_as_int8(value, &int_value), ==, ASDF_VALUE_OK);
    assert_int(int_value, ==, 1);
    assert_int(asdf_sequence_size(sequence), ==, 2);
    asdf_sequence_destroy(sequence);
    asdf_value_destroy(value);

    // Write the file out once more and check that the sequence is modified
    memset(buf, 0, size);
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    file = asdf_open((const void *)buf, size);
    assert_not_null(file);
    sequence = NULL;
    assert_int(asdf_get_sequence(file, "sequence", &sequence), ==, ASDF_VALUE_OK);
    assert_not_null(sequence);
    assert_int(asdf_sequence_size(sequence), ==, 2);
    value = asdf_sequence_get(sequence, 0);
    assert_not_null(value);
    assert_int(asdf_value_as_int8(value, &int_value), ==, ASDF_VALUE_OK);
    assert_int(int_value, ==, 0);
    asdf_value_destroy(value);
    value = asdf_sequence_get(sequence, 1);
    assert_not_null(value);
    assert_int(asdf_value_as_int8(value, &int_value), ==, ASDF_VALUE_OK);
    assert_int(int_value, ==, 2);
    asdf_value_destroy(value);
    asdf_sequence_destroy(sequence);
    asdf_close(file);

    free(buf);
    return MUNIT_OK;
}


MU_TEST(test_asdf_container_iter) {
    const char *path = get_fixture_file_path("value-types.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *container = asdf_get_value(file, "sequence");
    assert_not_null(container);

    asdf_container_iter_t *iter = asdf_container_iter_init(container);
    int8_t i8 = -1;
    int idx = 0;
    while (asdf_container_iter_next(&iter)) {
        assert_int(iter->index, ==, idx);
        assert_int(asdf_value_as_int8(iter->value, &i8), ==, ASDF_VALUE_OK);
        assert_int(i8, ==, idx);
        idx++;
    }
    assert_null(iter);
    asdf_value_destroy(container);

    // Test on a mapping now
    container = asdf_get_value(file, "mapping");
    assert_not_null(container);
    const char *s = NULL;
    const char *expected[] = {"foo", "bar"};
    iter = asdf_container_iter_init(container);
    idx = 0;
    while (asdf_container_iter_next(&iter)) {
        assert_string_equal(iter->key, expected[idx]);
        assert_int(iter->index, ==, idx);
        assert_int(asdf_value_as_string0(iter->value, &s), ==, ASDF_VALUE_OK);
        assert_string_equal(s, expected[idx]);
        idx++;
    }
    assert_null(iter);

    asdf_value_destroy(container);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_container_size) {
    const char *path = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "");
    assert_not_null(root);
    assert_int(asdf_container_size(root), ==, 4);
    asdf_value_t *d = asdf_mapping_get((asdf_mapping_t *)root, "d");
    assert_true(asdf_value_is_sequence(d));
    assert_int(asdf_container_size(d), ==, 2);
    asdf_value_t *d0 = asdf_sequence_get((asdf_sequence_t *)d, 0);
    assert_int(asdf_container_size(d0), ==, -1);
    asdf_value_destroy(d0);
    asdf_value_destroy(d);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


/** Regression test for :issue:`69` */
MU_TEST(test_value_copy_with_parent_path) {
    const char *filename = get_reference_file_path("1.6.0/basic.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "/history/extensions/0");
    assert_not_null(value);
    assert_true(asdf_value_is_mapping(value));

    asdf_mapping_t *map = (asdf_mapping_t *)value;
    asdf_value_t *ext_uri = asdf_mapping_get(map, "extension_uri");
    assert_not_null(ext_uri);

    // The test: Cloned values should still retain their original path, as should any
    // child values retrieved from them.
    asdf_value_t *value_copy = asdf_value_copy(value);
    assert_string_equal(asdf_value_path(value_copy), "/history/extensions/0");
    asdf_mapping_t *value_copy_map = NULL;
    asdf_value_as_mapping(value_copy, &value_copy_map);
    assert_not_null(value_copy_map);
    asdf_value_t *ext_uri_copy = asdf_mapping_get(value_copy_map, "extension_uri");
    assert_string_equal(asdf_value_path(ext_uri_copy), "/history/extensions/0/extension_uri");

    // Crucially, it has the full path; this is just the control case
    assert_string_equal(asdf_value_path(ext_uri), "/history/extensions/0/extension_uri");

    asdf_value_destroy(ext_uri_copy);
    asdf_value_destroy(value_copy);
    asdf_value_destroy(ext_uri);
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_file) {
    const char *filename = get_reference_file_path("1.6.0/basic.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "/history/extensions/0");
    assert_not_null(value);
    assert_ptr_equal(asdf_value_file(value), file);
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


static bool value_find_pred_a(asdf_value_t *value) {
    const char *str = NULL;
    asdf_value_err_t err = asdf_value_as_string0(value, &str);

    if (ASDF_VALUE_OK != err)
        return false;

    return strcmp(str, "a") == 0;
}


static bool value_find_pred_b(asdf_value_t *value) {
    const char *str = NULL;
    asdf_value_err_t err = asdf_value_as_string0(value, &str);

    if (ASDF_VALUE_OK != err)
        return false;

    return strcmp(str, "b") == 0;
}


MU_TEST(test_asdf_value_find_iter_ex_descend_mapping_only) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    asdf_find_iter_t *iter = asdf_find_iter_init_ex(
        root, value_find_pred_a, true, asdf_find_descend_mapping_only, 1);
    const char *str = NULL;
    asdf_value_err_t err;

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/a");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/c/a");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    assert_false(asdf_value_find_iter_next(&iter));
    assert_null(iter);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_find_iter_ex_descend_sequence_only) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    asdf_find_iter_t *iter = asdf_find_iter_init_ex(
        root, value_find_pred_a, true, asdf_find_descend_sequence_only, 1);
    const char *str = NULL;
    asdf_value_err_t err;

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/a");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/d/0");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    assert_false(asdf_value_find_iter_next(&iter));
    assert_null(iter);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_find_iter_max_depth) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    // When iteration is set with max_depth = 0 it should never descend into
    // any sub-collections, but should still find values at the top-level of
    // the input root collection
    asdf_find_iter_t *iter = asdf_find_iter_init_ex(
        root, value_find_pred_a, true, asdf_find_descend_all, 0);
    const char *str = NULL;
    asdf_value_err_t err;

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/a");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    assert_false(asdf_value_find_iter_next(&iter));
    assert_null(iter);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_find_ex) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    asdf_value_t *val = asdf_value_find_ex(
        root, value_find_pred_a, true, asdf_find_descend_all, 1);
    assert_not_null(val);
    const char *str = NULL;

    assert_string_equal(asdf_value_path(val), "/a");
    asdf_value_err_t err = asdf_value_as_string0(val, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");

    asdf_value_destroy(val);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_find_iter) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    asdf_find_iter_t *iter = asdf_find_iter_init(root, value_find_pred_b);
    const char *str = NULL;
    asdf_value_err_t err;

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    // BFS should find the value "b" at the top-level first
    assert_string_equal(asdf_value_path(iter->value), "/b");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "b");

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/c/b");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "b");

    assert_true(asdf_value_find_iter_next(&iter));
    assert_not_null(iter);
    assert_string_equal(asdf_value_path(iter->value), "/d/1");
    err = asdf_value_as_string0(iter->value, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "b");

    assert_false(asdf_value_find_iter_next(&iter));
    assert_null(iter);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_find) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    asdf_value_t *val = asdf_value_find(root, value_find_pred_b);
    assert_not_null(val);
    const char *str = NULL;
    // BFS should find the value "b" at the top-level first
    assert_string_equal(asdf_value_path(val), "/b");
    asdf_value_err_t err = asdf_value_as_string0(val, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "b");
    asdf_value_destroy(val);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


/**
 * Note: calling value find on a scalar *is* allowed, but it will simply
 * return the scalar value itself if it matches the predicate.
 *
 * In this case it is also a new copy of the original value so both need
 * to be freed.
 */
MU_TEST(test_asdf_value_find_on_scalar) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/a");
    assert_not_null(root);
    assert_true(asdf_value_is_scalar(root));

    asdf_value_t *val = asdf_value_find(root, value_find_pred_a);
    assert_not_null(val);
    const char *str = NULL;
    assert_string_equal(asdf_value_path(val), "/a");
    asdf_value_err_t err = asdf_value_as_string0(val, &str);
    assert_int(err, ==, ASDF_VALUE_OK);
    assert_string_equal(str, "a");
    asdf_value_destroy(val);
    asdf_value_destroy(root);

    root = asdf_get_value(file, "/b");
    assert_not_null(root);
    assert_true(asdf_value_is_scalar(root));
    val = asdf_value_find(root, value_find_pred_a);
    assert_null(val);

    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_path) {
    assert_null(asdf_value_path(NULL));
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "/d/0");
    assert_not_null(value);
    assert_string_equal(asdf_value_path(value), "/d/0");
    asdf_value_t *clone = asdf_value_copy(value);
    assert_string_equal(asdf_value_path(clone), "/d/0");
    asdf_value_destroy(value);
    asdf_value_destroy(clone);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_parent) {
    assert_null(asdf_value_path(NULL));
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "/d/1");
    assert_not_null(value);
    asdf_value_t *parent = asdf_value_parent(value);
    assert_not_null(parent);
    assert_string_equal(asdf_value_path(parent), "/d");
    asdf_value_t *root = asdf_value_parent(parent);
    assert_not_null(root);
    assert_string_equal(asdf_value_path(root), "/");
    assert_null(asdf_value_parent(root));
    asdf_value_destroy(root);
    asdf_value_destroy(parent);
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


/** This test is basically tautological :) */
MU_TEST(test_asdf_value_type_string) {
    assert_string_equal(asdf_value_type_string(-1), "<unknown>");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_SEQUENCE), "sequence");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_MAPPING), "mapping");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_SCALAR), "scalar");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_STRING), "string");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_BOOL), "bool");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_NULL), "null");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_INT8), "int8");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_INT16), "int16");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_INT32), "int32");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_INT64), "int64");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_UINT8), "uint8");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_UINT16), "uint16");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_UINT32), "uint32");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_UINT64), "uint64");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_FLOAT), "float");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_DOUBLE), "double");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_EXTENSION), "<extension>");
    assert_string_equal(asdf_value_type_string(ASDF_VALUE_TIMESTAMP), "timestamp");
    return MUNIT_OK;
}


/** Regression test for issue #75 */
MU_TEST(test_raw_value_type_preserved_after_type_resolution) {
    const char *filename = get_fixture_file_path("nested.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);
    asdf_value_t *root = asdf_get_value(file, "/");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));
    assert_true(asdf_value_is_container(root));

    asdf_meta_t *meta = NULL;
    assert_int(asdf_value_as_meta(root, &meta), ==, ASDF_VALUE_OK);
    assert_not_null(meta);

    assert_true(asdf_value_is_meta(root));
    assert_true(asdf_value_is_mapping(root));
    assert_true(asdf_value_is_container(root));

    // It can still be iterated over too, etc
    asdf_mapping_t *root_map = NULL;
    assert_int(asdf_value_as_mapping(root, &root_map), ==, ASDF_VALUE_OK);
    asdf_mapping_iter_t *iter = asdf_mapping_iter_init(root_map);
    assert_true(asdf_mapping_iter_next(&iter));
    asdf_value_t *a = iter->value;
    assert_string_equal(asdf_value_path(a), "/a");
    asdf_mapping_iter_destroy(iter);
    asdf_meta_destroy(meta);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


/** Test alias/anchor resolution -- for asdf_value_t it should be transparent */
MU_TEST(anchors) {
    const char *filename = get_fixture_file_path("anchors.asdf");
    asdf_file_t *file = asdf_open(filename, "r");
    assert_not_null(file);

    asdf_value_t *value = asdf_get_value(file, "string_alias");
    const char *string = NULL;
    assert_not_null(value);
    assert_true(asdf_value_is_string(value));
    assert_int(asdf_value_as_string0(value, &string), ==, ASDF_VALUE_OK);
    assert_string_equal(string, "string");
    asdf_value_destroy(value);

    // Test for an extension type
    value = asdf_get_value(file, "software_alias");
    asdf_software_t *software = NULL;
    assert_not_null(value);
    assert_true(asdf_value_is_software(value));
    assert_int(asdf_value_as_software(value, &software), ==, ASDF_VALUE_OK);
    assert_string_equal(software->name, "libasdf");
    assert_string_equal(software->version->version, "1.0.0");
    asdf_value_destroy(value);
    asdf_software_destroy(software);
    asdf_close(file);
    return MUNIT_OK;
}


/** Regression test for double-free bug on cloned extension values */
MU_TEST(regression_copy_extension_value) {
    const char *path = get_reference_file_path("1.6.0/basic.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    asdf_value_t *value = asdf_get_value(file, "data");
    assert_not_null(value);
    assert_true(asdf_value_is_ndarray(value));
    asdf_value_t *cloned = asdf_value_copy(value);
    assert_true(asdf_value_is_ndarray(cloned));
    assert_string_equal(asdf_value_path(value), asdf_value_path(cloned));
    asdf_value_destroy(value);
    asdf_value_destroy(cloned);
    asdf_close(file);
    return MUNIT_OK;
}

/** Regression test for overflow bug when reading negative integers */
MU_TEST(regression_read_min_int) {
    const char *path = get_fixture_file_path("scalars-out.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_INT_VALUE(int8, "int8", ASDF_VALUE_OK, INT8_MIN);
    CHECK_INT_VALUE(int16, "int16", ASDF_VALUE_OK, INT16_MIN);
    CHECK_INT_VALUE(int32, "int32", ASDF_VALUE_OK, INT32_MIN);
    CHECK_INT_VALUE(int64, "int64", ASDF_VALUE_OK, INT64_MIN);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(regression_read_flt_max) {
    const char *path = get_fixture_file_path("scalars-out.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_FLOAT_VALUE(float, "float", ASDF_VALUE_OK, FLT_MAX);
    CHECK_FLOAT_VALUE(double, "double", ASDF_VALUE_OK, DBL_MAX);
    CHECK_FLOAT_VALUE(float, "double", ASDF_VALUE_ERR_OVERFLOW, DBL_MAX);
    asdf_close(file);
    return MUNIT_OK;
}


// asdf_value_copy on an attached node should use a shallow reference rather
// than a full deep copy.  This is important for deeply nested structures (e.g.
// GWCS pipeline transform trees) which would otherwise exceed libfyaml's
// hard-coded recursive copy depth limit.
MU_TEST(test_asdf_value_copy_attached_shallow) {
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);

    // Create a 20-level deep nested mapping by setting a value at a long path.
    // Each slash-separated component materialises an intermediate mapping node.
    assert_int(asdf_set_int32(
        file,
        "a0/a1/a2/a3/a4/a5/a6/a7/a8/a9/a10/a11/a12/a13/a14/a15/a16/a17/a18/a19",
        42), ==, ASDF_VALUE_OK);

    // Retrieve the root-level mapping -- it is now attached to the document and
    // has a subtree 20 levels deep.
    asdf_value_t *root = asdf_get_value(file, "a0");
    assert_not_null(root);
    assert_true(asdf_value_is_mapping(root));

    // Clone should succeed even though the subtree exceeds the libfyaml deep-copy
    // depth limit; for attached nodes we take a shallow reference instead.
    asdf_value_t *clone = asdf_value_copy(root);
    assert_not_null(clone);
    assert_true(asdf_value_is_mapping(clone));

    asdf_value_destroy(clone);
    asdf_value_destroy(root);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_read_scalars_out) {
    const char *path = get_fixture_file_path("scalars-out.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    double out = 0.0;
    CHECK_FLOAT_VALUE(double, "double_1e_8", ASDF_VALUE_OK, 1e-8);
    CHECK_FLOAT_VALUE(double, "double_2e_8", ASDF_VALUE_OK, 2e-8);
    CHECK_FLOAT_VALUE(double, "double_1_5e_8", ASDF_VALUE_OK, 1.5e-8);
    CHECK_FLOAT_VALUE(double, "double_0_1", ASDF_VALUE_OK, 0.1);
    CHECK_FLOAT_VALUE(double, "double_1", ASDF_VALUE_OK, 1.0);
    CHECK_FLOAT_VALUE(double, "double_100", ASDF_VALUE_OK, 100.0);
    CHECK_FLOAT_VALUE(double, "double_neg_zero", ASDF_VALUE_OK, -0.0);
    CHECK_FLOAT_VALUE(double, "double_1e15", ASDF_VALUE_OK, 1e15);
    CHECK_FLOAT_VALUE(double, "double_1e16", ASDF_VALUE_OK, 1e16);
    CHECK_FLOAT_VALUE(double, "double_1e_4", ASDF_VALUE_OK, 1e-4);
    CHECK_FLOAT_VALUE(double, "double_1e_5", ASDF_VALUE_OK, 1e-5);
    CHECK_FLOAT_VALUE(double, "double_min", ASDF_VALUE_OK, 5e-324);
    CHECK_FLOAT_VALUE(double, "double_neg_inf", ASDF_VALUE_OK, -INFINITY);
    assert_int(asdf_get_double(file, "double_nan", &out), ==, ASDF_VALUE_OK);
    assert_true(isnan(out));
    assert_int(asdf_get_double(file, "double_neg_zero", &out), ==, ASDF_VALUE_OK);
    assert_true(signbit(out));
    CHECK_FLOAT_VALUE(float, "float_0_1", ASDF_VALUE_OK, 0.1F);
    CHECK_FLOAT_VALUE(float, "float_1e_8", ASDF_VALUE_OK, 1e-8F);
    CHECK_FLOAT_VALUE(float, "float_2_24", ASDF_VALUE_OK, 16777216.0F);
    CHECK_STR_VALUE("str_yes", "yes");
    CHECK_STR_VALUE("str_Off", "Off");
    CHECK_STR_VALUE("str_n", "n");
    CHECK_STR_VALUE("str_empty", "");
    CHECK_STR_VALUE("str_tilde", "~");
    CHECK_STR_VALUE("str_null", "null");
    CHECK_STR_VALUE("str_int", "123");
    CHECK_STR_VALUE("str_float_no_dot", "1e-08");
    CHECK_STR_VALUE("str_yaml12_oct", "0o17");
    CHECK_STR_VALUE("str_base60", "1:30");
    CHECK_STR_VALUE("str_inf", ".inf");
    CHECK_STR_VALUE("str_timestamp", "2001-12-14");
    CHECK_STR_VALUE("str_merge", "<<");
    CHECK_STR_VALUE("str_version", "1.2.3");
    CHECK_STR_VALUE("str_no_way", "no way");
    // A quoted timestamp-like string stays a string
    CHECK_VALUE_TYPE("str_timestamp", ASDF_VALUE_STRING);
    CHECK_TIMESTAMP("ts_utc", TS_UTC);
    CHECK_TIMESTAMP("ts_offset", TS_OFFSET);
    CHECK_TIMESTAMP("ts_offset_minutes", TS_OFFSET_MINUTES);
    CHECK_TIMESTAMP("ts_no_tz", TS_NO_TZ);
    CHECK_TIMESTAMP("ts_date", TS_DATE);
    CHECK_TIMESTAMP("ts_epoch", TS_EPOCH);
    CHECK_TIMESTAMP("ts_pre_epoch", TS_PRE_EPOCH);
    CHECK_INT_VALUE(int8, "on", ASDF_VALUE_OK, 1);
    asdf_close(file);
    return MUNIT_OK;
}


/** Many doubles and floats round-trip exactly through the emitter */
MU_TEST(test_float_emission_round_trip) {
    void *buf = NULL;
    size_t n_vals = 5000;
    size_t size = 0;
    size_t idx = 0;
    double d_val = 0.0;
    float f_val = 0.0F;
    double *vals = malloc(n_vals * sizeof(double));
    asdf_sequence_t *doubles = NULL;
    asdf_sequence_t *floats = NULL;
    asdf_sequence_iter_t *d_iter = NULL;
    asdf_sequence_iter_t *f_iter = NULL;

    assert_not_null(vals);

    for (idx = 0; idx < n_vals; idx++) {
        /* Mantissa and exponent spread across the whole double range */
        double mant = (double)munit_rand_uint32() / UINT32_MAX + 1.0;
        int exponent = (int)(munit_rand_uint32() % 2000) - 1000;
        vals[idx] = ldexp(mant, exponent) * ((idx % 2) ? -1 : 1);
    }

    /* Write the double/float values into YAML sequences to read back in */
    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    doubles = asdf_sequence_create(file);
    floats = asdf_sequence_create(file);
    assert_not_null(doubles);
    assert_not_null(floats);

    for (idx = 0; idx < n_vals; idx++) {
        assert_int(asdf_sequence_append_double(doubles, vals[idx]), ==, ASDF_VALUE_OK);
        assert_int(asdf_sequence_append_float(floats, (float)vals[idx]), ==, ASDF_VALUE_OK);
    }

    assert_int(asdf_set_sequence(file, "doubles", doubles), ==, ASDF_VALUE_OK);
    assert_int(asdf_set_sequence(file, "floats", floats), ==, ASDF_VALUE_OK);
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);

    /* Test accurate round-trip of all values */
    file = asdf_open_mem(buf, size);
    assert_not_null(file);
    assert_int(asdf_get_sequence(file, "doubles", &doubles), ==, ASDF_VALUE_OK);
    assert_int(asdf_get_sequence(file, "floats", &floats), ==, ASDF_VALUE_OK);
    d_iter = asdf_sequence_iter_init(doubles);
    f_iter = asdf_sequence_iter_init(floats);

    for (idx = 0; idx < n_vals; idx++) {
        assert_true(asdf_sequence_iter_next(&d_iter));
        assert_true(asdf_sequence_iter_next(&f_iter));
        assert_int(asdf_value_as_double(d_iter->value, &d_val), ==, ASDF_VALUE_OK);
        assert_double(d_val, ==, vals[idx]);
        // Out-of-range floats were emitted as -/+.inf
        assert_int(asdf_value_as_float(f_iter->value, &f_val), ==, ASDF_VALUE_OK);
        assert_float(f_val, ==, (float)vals[idx]);
    }

    assert_false(asdf_sequence_iter_next(&d_iter));
    assert_false(asdf_sequence_iter_next(&f_iter));
    asdf_sequence_destroy(doubles);
    asdf_sequence_destroy(floats);
    asdf_close(file);
    asdf_free(buf);
    free(vals);
    return MUNIT_OK;
}


/** Float emission and parsing are independent of LC_NUMERIC */
MU_TEST(test_float_locale_independent) {
    /* de_DE and fr_FR use , for the decimal; try any one of these */
    const char *locales[] = {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8", NULL};
    const char *old_locale = setlocale(LC_NUMERIC, NULL);
    char *saved = old_locale ? strdup(old_locale) : NULL;
    const char **locale = locales;
    void *buf = NULL;
    size_t size = 0;
    double d_val = 0.0;

    for (; *locale; locale++) {
        if (setlocale(LC_NUMERIC, *locale))
            break;
    }

    /* If none of the above locales are installed, just skip the test */
    if (!*locale) {
        free(saved);
        return MUNIT_SKIP;
    }

    asdf_file_t *file = asdf_open(NULL);
    assert_not_null(file);
    assert_int(asdf_set_double(file, "val", 1.5), ==, ASDF_VALUE_OK);
    assert_int(asdf_write_to(file, &buf, &size), ==, 0);
    asdf_close(file);
    assert_not_null(memmem(buf, size, "\nval: 1.5\n", 10));

    file = asdf_open_mem(buf, size);
    assert_not_null(file);
    assert_int(asdf_get_double(file, "val", &d_val), ==, ASDF_VALUE_OK);
    assert_double(d_val, ==, 1.5);
    asdf_close(file);
    asdf_free(buf);

    setlocale(LC_NUMERIC, saved ? saved : "C");
    free(saved);
    return MUNIT_OK;
}


MU_TEST(test_timestamp_types) {
    const char *path = get_fixture_file_path("timestamps.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    assert_not_null(file);
    CHECK_VALUE_TYPE("canonical", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("valid_iso8601", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("space_separated", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("no_time_zone", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("date", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("utc_offset_plus", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("utc_offset_space_z", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("single_digit_fields", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("empty_fraction", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("long_fraction", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("leap_second", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("leap_day", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("pre_epoch", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("year_zero", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("max_year", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("python_asdf", ASDF_VALUE_TIMESTAMP);
    CHECK_VALUE_TYPE("tagged", ASDF_VALUE_TIMESTAMP);
    // Explicitly tagged but not a valid timestamp
    CHECK_VALUE_TYPE("tagged_invalid", ASDF_VALUE_UNKNOWN);
    // Not timestamps
    CHECK_VALUE_TYPE("quoted", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("tagged_str", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("invalid_date", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("invalid_month", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("zero_month", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("zero_day", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("invalid_hour", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("invalid_tz_hour", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("single_digit_date_only", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("no_seconds", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("lowercase_z", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("trailing_garbage", ASDF_VALUE_STRING);
    CHECK_VALUE_TYPE("problem_for_our_distant_descendants", ASDF_VALUE_STRING);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_asdf_value_as_timestamp) {
    const char *path = get_fixture_file_path("timestamps.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    asdf_timestamp_t ts = {0};
    asdf_value_t *value = NULL;
    assert_not_null(file);
    CHECK_TIMESTAMP("canonical", {1008385183, 100000000, 0, 0});
    CHECK_TIMESTAMP("valid_iso8601", {1008385183, 100000000, ASDF_UTC_OFFSET(-5, 0), 0});
    CHECK_TIMESTAMP("space_separated", {1008385183, 100000000, ASDF_UTC_OFFSET(-5, 0), 0});
    CHECK_TIMESTAMP("no_time_zone", {1008385183, 100000000, 0, ASDF_TIMESTAMP_NO_TZ});
    CHECK_TIMESTAMP("date", {1039824000, 0, 0, ASDF_TIMESTAMP_DATE_ONLY});
    CHECK_TIMESTAMP("utc_offset_plus", {1008385183, 0, ASDF_UTC_OFFSET(5, 30), 0});
    CHECK_TIMESTAMP("utc_offset_space_z", {1008385183, 0, 0, 0});
    CHECK_TIMESTAMP("single_digit_fields", {978660184, 0, 0, 0});
    CHECK_TIMESTAMP("empty_fraction", {1008385183, 0, 0, 0});
    // Digits past nanoseconds are truncated
    CHECK_TIMESTAMP("long_fraction", {1008385183, 123456789, 0, 0});
    // 23:59:60 is folded into the next day
    CHECK_TIMESTAMP("leap_second", {1483228800, 0, 0, 0});
    CHECK_TIMESTAMP("leap_day", {951782400, 0, 0, ASDF_TIMESTAMP_DATE_ONLY});
    CHECK_TIMESTAMP("pre_epoch", {-1, 500000000, 0, 0});
    CHECK_TIMESTAMP("year_zero", {-62167219200, 0, 0, ASDF_TIMESTAMP_DATE_ONLY});
    CHECK_TIMESTAMP("max_year", {253402300799, 0, 0, 0});
    CHECK_TIMESTAMP("python_asdf", {1760448401, 0, 0, 0});
    CHECK_TIMESTAMP("tagged", {1008288000, 0, 0, ASDF_TIMESTAMP_DATE_ONLY});

    assert_false(asdf_is_timestamp(file, "tagged_invalid"));
    assert_int(asdf_get_timestamp(file, "tagged_invalid", &ts), ==, ASDF_VALUE_ERR_PARSE_FAILURE);
    assert_false(asdf_is_timestamp(file, "quoted"));
    assert_int(asdf_get_timestamp(file, "quoted", &ts), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    assert_int(asdf_get_timestamp(file, "does_not_exist", &ts), ==, ASDF_VALUE_ERR_NOT_FOUND);

    // Through the generic type accessors
    value = asdf_get_value(file, "canonical");
    assert_not_null(value);
    assert_true(asdf_value_is_type(value, ASDF_VALUE_TIMESTAMP));
    assert_true(asdf_value_is_type(value, ASDF_VALUE_SCALAR));
    assert_false(asdf_value_is_type(value, ASDF_VALUE_DOUBLE));
    memset(&ts, 0, sizeof(ts));
    assert_int(asdf_value_as_type(value, ASDF_VALUE_TIMESTAMP, &ts), ==, ASDF_VALUE_OK);
    assert_int64(ts.seconds, ==, 1008385183);
    assert_int32(ts.nanoseconds, ==, 100000000);
    assert_int(asdf_value_as_timestamp(value, NULL), ==, ASDF_VALUE_OK);
    asdf_value_destroy(value);

    value = asdf_get_value(file, "quoted");
    assert_not_null(value);
    assert_false(asdf_value_is_type(value, ASDF_VALUE_TIMESTAMP));
    assert_int(
        asdf_value_as_type(value, ASDF_VALUE_TIMESTAMP, &ts), ==, ASDF_VALUE_ERR_TYPE_MISMATCH);
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


/* Timestamps can still be read as strings, giving their text as written */
MU_TEST(test_timestamp_as_string) {
    const char *path = get_fixture_file_path("timestamps.asdf");
    asdf_file_t *file = asdf_open(path, "r");
    const char *str = NULL;
    size_t len = 0;
    asdf_value_t *value = NULL;
    assert_not_null(file);
    CHECK_STR_VALUE("canonical", "2001-12-15T02:59:43.1Z");
    CHECK_STR_VALUE("space_separated", "2001-12-14 21:59:43.10 -5");
    CHECK_STR_VALUE("date", "2002-12-14");
    assert_true(asdf_is_string(file, "canonical"));
    assert_int(asdf_get_string0(file, "date", &str), ==, ASDF_VALUE_OK);
    assert_string_equal(str, "2002-12-14");

    value = asdf_get_value(file, "date");
    assert_not_null(value);
    assert_true(asdf_value_is_type(value, ASDF_VALUE_STRING));
    str = NULL;
    assert_int(asdf_value_as_type(value, ASDF_VALUE_STRING, (void *)&str), ==, ASDF_VALUE_OK);
    assert_string_equal(str, "2002-12-14");
    assert_int(asdf_value_as_string(value, &str, &len), ==, ASDF_VALUE_OK);
    assert_size(len, ==, strlen("2002-12-14"));
    asdf_value_destroy(value);
    asdf_close(file);
    return MUNIT_OK;
}


#define CHECK_SEQUENCE_STR(sequence, index, expected) \
    do { \
        const char *__str = NULL; \
        asdf_value_t *__item = asdf_sequence_get((sequence), (index)); \
        assert_not_null(__item); \
        assert_int(asdf_value_as_scalar0(__item, &__str), ==, ASDF_VALUE_OK); \
        assert_string_equal(__str, (expected)); \
        asdf_value_destroy(__item); \
    } while (0)


/* Timestamps that cannot be written as YAML timestamps */
MU_TEST(test_timestamp_emit_invalid) {
    asdf_file_t *file = asdf_open(NULL);
    asdf_mapping_t *mapping = NULL;
    asdf_sequence_t *sequence = NULL;
    // 9999-12-31T23:59:59Z
    const int64_t max_seconds = 253402300799;
    // 0000-01-01T00:00:00Z
    const int64_t min_seconds = -62167219200;
    const asdf_timestamp_t invalid[] = {
        {0, -1, 0, 0},
        {0, 1000000000, 0, 0},
        // Not a whole number of minutes
        {0, 0, 30, 0},
        {0, 0, ASDF_UTC_OFFSET(24, 0), 0},
        {0, 0, ASDF_UTC_OFFSET(-24, 0), 0},
        {max_seconds + 1, 0, 0, 0},
        // The local time is in year 10000 even though UTC is not
        {max_seconds, 0, ASDF_UTC_OFFSET(1, 0), 0},
        {min_seconds - 1, 0, 0, 0},
        {INT64_MAX, 0, 0, 0},
        {INT64_MIN, 0, 0, 0},
    };
    const size_t n_invalid = sizeof(invalid) / sizeof(invalid[0]);

    assert_not_null(file);
    mapping = asdf_mapping_create(file);
    assert_not_null(mapping);
    sequence = asdf_sequence_create(file);
    assert_not_null(sequence);

    for (size_t idx = 0; idx < n_invalid; idx++) {
        assert_null(asdf_value_of_timestamp(file, &invalid[idx]));
        assert_int(asdf_set_timestamp(file, "ts", &invalid[idx]), ==, ASDF_VALUE_ERR_EMIT_FAILURE);
        assert_int(
            asdf_mapping_set_timestamp(mapping, "ts", &invalid[idx]),
            ==,
            ASDF_VALUE_ERR_EMIT_FAILURE);
        assert_int(
            asdf_sequence_append_timestamp(sequence, &invalid[idx]),
            ==,
            ASDF_VALUE_ERR_EMIT_FAILURE);
    }

    assert_null(asdf_value_of_timestamp(file, NULL));
    assert_false(asdf_is_timestamp(file, "ts"));
    assert_int(asdf_mapping_size(mapping), ==, 0);
    assert_int(asdf_sequence_size(sequence), ==, 0);

    // The extremes that can be written
    assert_int(
        asdf_sequence_append_timestamp(sequence, &(asdf_timestamp_t){max_seconds, 999999999, 0, 0}),
        ==,
        ASDF_VALUE_OK);
    assert_int(
        asdf_sequence_append_timestamp(sequence, &(asdf_timestamp_t){min_seconds, 0, 0, 0}),
        ==,
        ASDF_VALUE_OK);
    // DATE_ONLY writes the local date, with no time or UTC offset
    assert_int(
        asdf_sequence_append_timestamp(
            sequence,
            &(asdf_timestamp_t){
                1008385183, 100000000, ASDF_UTC_OFFSET(-5, 0), ASDF_TIMESTAMP_DATE_ONLY}),
        ==,
        ASDF_VALUE_OK);
    CHECK_SEQUENCE_STR(sequence, 0, "9999-12-31T23:59:59.999999999Z");
    CHECK_SEQUENCE_STR(sequence, 1, "0000-01-01T00:00:00Z");
    CHECK_SEQUENCE_STR(sequence, 2, "2001-12-14");

    asdf_mapping_destroy(mapping);
    asdf_sequence_destroy(sequence);
    asdf_close(file);
    return MUNIT_OK;
}


MU_TEST(test_timestamp_from_to_tm) {
    struct tm wall = {
        .tm_year = 2025 - 1900, .tm_mon = 6 - 1, .tm_mday = 1, .tm_hour = 14, .tm_min = 30};
    struct tm out = {0};
    asdf_timestamp_t ts = {0};

    assert_int(ASDF_UTC_OFFSET(2, 0), ==, 7200);
    assert_int(ASDF_UTC_OFFSET(-3, 30), ==, -12600);
    assert_int(ASDF_UTC_OFFSET(5, 45), ==, 20700);
    assert_int(ASDF_UTC_OFFSET(0, -30), ==, -1800);

    // 14:30 local at UTC+02:00 is 12:30 UTC
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 5, ASDF_UTC_OFFSET(2, 0)), ==, 0);
    assert_int64(ts.seconds, ==, 1748781000);
    assert_int32(ts.nanoseconds, ==, 5);
    assert_int32(ts.utc_offset, ==, 7200);
    assert_uint32(ts.flags, ==, 0);

    assert_int(asdf_timestamp_to_tm(&ts, &out, true), ==, 0);
    assert_int(out.tm_year, ==, 2025 - 1900);
    assert_int(out.tm_mon, ==, 6 - 1);
    assert_int(out.tm_mday, ==, 1);
    assert_int(out.tm_hour, ==, 14);
    assert_int(out.tm_min, ==, 30);
    assert_int(out.tm_sec, ==, 0);
    // Sunday, and the 152nd day of the year
    assert_int(out.tm_wday, ==, 0);
    assert_int(out.tm_yday, ==, 151);
    assert_int(out.tm_isdst, ==, 0);

    assert_int(asdf_timestamp_to_tm(&ts, &out, false), ==, 0);
    assert_int(out.tm_mday, ==, 1);
    assert_int(out.tm_hour, ==, 12);
    assert_int(out.tm_min, ==, 30);

    // Negative offsets with minutes; local 2001-12-14 23:29:43 at -03:30
    wall = (struct tm){
        .tm_year = 2001 - 1900,
        .tm_mon = 12 - 1,
        .tm_mday = 14,
        .tm_hour = 23,
        .tm_min = 29,
        .tm_sec = 43};
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 0, ASDF_UTC_OFFSET(-3, 30)), ==, 0);
    assert_int64(ts.seconds, ==, 1008385183);
    // The UTC date is the next day
    assert_int(asdf_timestamp_to_tm(&ts, &out, false), ==, 0);
    assert_int(out.tm_mday, ==, 15);
    assert_int(out.tm_hour, ==, 2);
    assert_int(out.tm_min, ==, 59);

    // Out-of-range fields are normalized like mktime: January 32 is February 1,
    // and month 12 is January of the next year
    wall = (struct tm){.tm_year = 2024 - 1900, .tm_mon = 0, .tm_mday = 32};
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 0, 0), ==, 0);
    assert_int64(ts.seconds, ==, 1706745600);
    wall = (struct tm){.tm_year = 2024 - 1900, .tm_mon = 12, .tm_mday = 1};
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 0, 0), ==, 0);
    assert_int64(ts.seconds, ==, 1735689600);

    // Before the epoch: 1969-12-31T23:59:59Z, a Wednesday
    ts = (asdf_timestamp_t){-1, 0, 0, 0};
    assert_int(asdf_timestamp_to_tm(&ts, &out, false), ==, 0);
    assert_int(out.tm_year, ==, 1969 - 1900);
    assert_int(out.tm_mon, ==, 11);
    assert_int(out.tm_mday, ==, 31);
    assert_int(out.tm_hour, ==, 23);
    assert_int(out.tm_sec, ==, 59);
    assert_int(out.tm_wday, ==, 3);
    assert_int(out.tm_yday, ==, 364);

    // Invalid arguments
    wall = (struct tm){.tm_year = 2025 - 1900, .tm_mday = 1};
    assert_int(asdf_timestamp_from_tm(&ts, &wall, -1, 0), ==, -1);
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 1000000000, 0), ==, -1);
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 0, 30), ==, -1);
    assert_int(asdf_timestamp_from_tm(&ts, &wall, 0, ASDF_UTC_OFFSET(24, 0)), ==, -1);
    assert_int(asdf_timestamp_from_tm(NULL, &wall, 0, 0), ==, -1);
    assert_int(asdf_timestamp_from_tm(&ts, NULL, 0, 0), ==, -1);
    assert_int(asdf_timestamp_to_tm(NULL, &out, false), ==, -1);
    assert_int(asdf_timestamp_to_tm(&ts, NULL, false), ==, -1);
    ts = (asdf_timestamp_t){INT64_MAX, 0, 0, 0};
    assert_int(asdf_timestamp_to_tm(&ts, &out, false), ==, -1);
    ts = (asdf_timestamp_t){INT64_MAX, 0, ASDF_UTC_OFFSET(1, 0), 0};
    assert_int(asdf_timestamp_to_tm(&ts, &out, true), ==, -1);
    return MUNIT_OK;
}


MU_TEST(test_timestamp_timespec_now) {
    struct timespec spec = {.tv_sec = 1008385183, .tv_nsec = 100000000};
    asdf_timestamp_t ts = {0};

    assert_int(asdf_timestamp_from_timespec(&ts, &spec), ==, 0);
    assert_int64(ts.seconds, ==, 1008385183);
    assert_int32(ts.nanoseconds, ==, 100000000);
    assert_int32(ts.utc_offset, ==, 0);
    assert_uint32(ts.flags, ==, 0);

    spec = (struct timespec){0};
    assert_int(asdf_timestamp_to_timespec(&ts, &spec), ==, 0);
    assert_int64((int64_t)spec.tv_sec, ==, 1008385183);
    assert_long(spec.tv_nsec, ==, 100000000);

    spec.tv_nsec = 1000000000;
    assert_int(asdf_timestamp_from_timespec(&ts, &spec), ==, -1);
    spec.tv_nsec = -1;
    assert_int(asdf_timestamp_from_timespec(&ts, &spec), ==, -1);
    assert_int(asdf_timestamp_from_timespec(NULL, &spec), ==, -1);
    ts.nanoseconds = -1;
    assert_int(asdf_timestamp_to_timespec(&ts, &spec), ==, -1);

    // Sanity check: the current time is after this was written
    memset(&ts, 0xff, sizeof(ts));
    assert_int(asdf_timestamp_now(&ts), ==, 0);
    assert_int64(ts.seconds, >, 1765000000);
    assert_int32(ts.nanoseconds, >=, 0);
    assert_int32(ts.nanoseconds, <, 1000000000);
    assert_int32(ts.utc_offset, ==, 0);
    assert_uint32(ts.flags, ==, 0);
    assert_int(asdf_timestamp_now(NULL), ==, -1);
    return MUNIT_OK;
}


MU_TEST_SUITE(
    value,
    MU_RUN_TEST(test_asdf_value_get_type),
    MU_RUN_TEST(test_timestamp_types),
    MU_RUN_TEST(test_asdf_value_as_timestamp),
    MU_RUN_TEST(test_timestamp_as_string),
    MU_RUN_TEST(test_timestamp_emit_invalid),
    MU_RUN_TEST(test_timestamp_from_to_tm),
    MU_RUN_TEST(test_timestamp_timespec_now),
    MU_RUN_TEST(test_asdf_value_as_string),
    MU_RUN_TEST(test_asdf_value_as_string0),
    MU_RUN_TEST(test_asdf_value_as_scalar),
    MU_RUN_TEST(test_asdf_value_as_scalar0),
    MU_RUN_TEST(test_asdf_value_as_bool),
    MU_RUN_TEST(test_asdf_value_is_bool),
    MU_RUN_TEST(test_asdf_value_is_null),
    MU_RUN_TEST(test_asdf_value_is_int),
    MU_RUN_TEST(test_asdf_value_as_int8),
    MU_RUN_TEST(test_asdf_value_is_int8),
    MU_RUN_TEST(test_asdf_value_as_int16),
    MU_RUN_TEST(test_asdf_value_is_int16),
    MU_RUN_TEST(test_asdf_value_as_int32),
    MU_RUN_TEST(test_asdf_value_is_int32),
    MU_RUN_TEST(test_asdf_value_as_int64),
    MU_RUN_TEST(test_asdf_value_is_int64),
    MU_RUN_TEST(test_asdf_value_as_uint8),
    MU_RUN_TEST(test_asdf_value_is_uint8),
    MU_RUN_TEST(test_asdf_value_as_uint16),
    MU_RUN_TEST(test_asdf_value_is_uint16),
    MU_RUN_TEST(test_asdf_value_as_uint32),
    MU_RUN_TEST(test_asdf_value_is_uint32),
    MU_RUN_TEST(test_asdf_value_as_uint64),
    MU_RUN_TEST(test_asdf_value_is_uint64),
    MU_RUN_TEST(test_asdf_value_as_uint64_on_bigint),
    MU_RUN_TEST(test_asdf_value_as_float),
    MU_RUN_TEST(test_asdf_value_is_float),
    MU_RUN_TEST(test_asdf_value_as_double),
    MU_RUN_TEST(test_asdf_value_as_double_from_int),
    MU_RUN_TEST(test_asdf_value_as_type),
    MU_RUN_TEST(test_asdf_value_is_type),
    MU_RUN_TEST(test_asdf_value_of_mapping),
    MU_RUN_TEST(test_asdf_value_of_sequence),
    MU_RUN_TEST(test_asdf_value_of_type),
    MU_RUN_TEST(test_value_tagged_strings),
    MU_RUN_TEST(test_asdf_mapping_create),
    MU_RUN_TEST(test_asdf_iter_destroy_null),
    MU_RUN_TEST(test_asdf_mapping_iter),
    MU_RUN_TEST(test_asdf_mapping_get),
    MU_RUN_TEST(test_asdf_mapping_pop),
    MU_RUN_TEST(test_asdf_mapping_set_scalars),
    MU_RUN_TEST(test_asdf_mapping_set_overwrite),
    MU_RUN_TEST(test_asdf_sequence_append),
    MU_RUN_TEST(test_asdf_sequence_create),
    MU_RUN_TEST(test_asdf_sequence_iter),
    MU_RUN_TEST(test_asdf_sequence_get),
    MU_RUN_TEST(test_asdf_sequence_pop),
    MU_RUN_TEST(test_asdf_container_iter),
    MU_RUN_TEST(test_asdf_container_size),
    MU_RUN_TEST(test_value_copy_with_parent_path),
    MU_RUN_TEST(test_asdf_value_file),
    MU_RUN_TEST(test_asdf_value_find_iter_ex_descend_mapping_only),
    MU_RUN_TEST(test_asdf_value_find_iter_ex_descend_sequence_only),
    MU_RUN_TEST(test_asdf_value_find_iter_max_depth),
    MU_RUN_TEST(test_asdf_value_find_ex),
    MU_RUN_TEST(test_asdf_value_find_iter),
    MU_RUN_TEST(test_asdf_value_find),
    MU_RUN_TEST(test_asdf_value_find_on_scalar),
    MU_RUN_TEST(test_asdf_value_path),
    MU_RUN_TEST(test_asdf_value_parent),
    MU_RUN_TEST(test_asdf_value_type_string),
    MU_RUN_TEST(test_raw_value_type_preserved_after_type_resolution),
    MU_RUN_TEST(anchors),
    // TODO: Maybe set up a separate test suite for regression tests
    MU_RUN_TEST(regression_copy_extension_value),
    MU_RUN_TEST(regression_read_min_int),
    MU_RUN_TEST(regression_read_flt_max),
    MU_RUN_TEST(test_asdf_value_copy_attached_shallow),
    MU_RUN_TEST(test_read_scalars_out),
    MU_RUN_TEST(test_float_emission_round_trip),
    MU_RUN_TEST(test_float_locale_independent)
);


MU_RUN_SUITE(value);
