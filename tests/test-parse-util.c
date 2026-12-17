#include <stdlib.h>
#include <string.h>

#include "munit.h"
#include "util.h"

#include "parse_util.h"


/**
 * Test parsing the absolute bare minimum ASDF file that can be parsed without errors
 *
 * It just consists of the #ASDF and #ASDF_STANDARD comments, and nothing more
 */
MU_TEST(test_is_yaml_1_1_directive) {
    assert_false(is_yaml_1_1_directive("", 0));
    // Wrong buffer size given
    assert_false(is_yaml_1_1_directive("%YAML 1.1\n", 8));
    assert_true(is_yaml_1_1_directive("%YAML 1.1\n", 10));
    assert_true(is_yaml_1_1_directive("%YAML 1.1\r\n", 11));
    return MUNIT_OK;
}


MU_TEST(test_is_generic_yaml_directive) {
    assert_false(is_generic_yaml_directive("", 0));
    // Wrong buffer size given
    assert_false(is_generic_yaml_directive("%YAML 2.0\n", 0));

    assert_false(is_generic_yaml_directive("miscellaneous garbage\n", 22));
    assert_true(is_generic_yaml_directive("%YAML 2.0\n", 10));
    assert_true(is_generic_yaml_directive("%YAML 2.0\r\n", 11));
    assert_true(is_generic_yaml_directive("%YAML 22.22\n", 12));
    assert_false(is_generic_yaml_directive("%YAML\n", 6));
    assert_false(is_generic_yaml_directive("%YAML ABC\n", 10));
    assert_false(is_generic_yaml_directive("%YAML 222", 10));
    assert_false(is_generic_yaml_directive("%YAML 2.A\n", 10));
    return MUNIT_OK;
}


/**
 * Check that the directive is never read past the given length
 *
 * Each buffer is heap-allocated at exactly its length, with no trailing NULL,
 * so that an over-read is caught by ASan.
 */
MU_TEST(test_is_generic_yaml_directive_bounds) {
    const char *truncated[] = {"%YAML 2", "%YAML 2.", "%YAML 2.0", "%YAML 2.0\r"};
    char *buf = NULL;
    size_t len = 0;

    for (size_t idx = 0; idx < ARRAY_SIZE(truncated); idx++) {
        len = strlen(truncated[idx]);
        buf = malloc(len);
        assert_not_null(buf);
        memcpy(buf, truncated[idx], len);
        assert_false(is_generic_yaml_directive(buf, len));
        free(buf);
    }

    return MUNIT_OK;
}


MU_TEST_SUITE(
    parse_util,
    MU_RUN_TEST(test_is_yaml_1_1_directive),
    MU_RUN_TEST(test_is_generic_yaml_directive),
    MU_RUN_TEST(test_is_generic_yaml_directive_bounds)
);


MU_RUN_SUITE(parse_util);
