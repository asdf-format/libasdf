# Tests
# 'check' comes from 'make check'
AM_CPPFLAGS = \
    -I$(top_srcdir)/include \
    -I$(top_builddir)/include \
    -I$(top_srcdir)/third_party/STC/include \
    -I$(top_srcdir)/src

asdf_standard_dir = $(abs_top_srcdir)/asdf-standard
asdf_standard_submodule = $(asdf_standard_dir)/.git
munit_dir = $(top_builddir)/tests/munit
munit_submodule = $(munit_dir)/.git
munit_cflags = -std=gnu11 -I$(top_srcdir)/tests
munit_ldflags = $(builddir)/libmunit.a
submodules = $(asdf_standard_submodule) $(munit_submodule)

$(asdf_standard_submodule) $(munit_submodule):
	@if test -d $(top_srcdir)/.git; then \
	    echo "Initializing submodules $@ ..."; \
	    git submodule update --init --recursive; \
	    git config submodule.tests/munit.ignore untracked; \
	else \
	    echo "Skipping submodule init: not in a Git repository"; \
	fi


@VALGRIND_CHECK_RULES@

unit_tests = \
    test-block.unit \
    test-compression.unit \
    test-core-extensions.unit \
    test-emitter.unit \
    test-error.unit \
    test-event.unit \
    test-extension.unit \
    test-file.unit \
    test-log.unit \
    test-ndarray.unit \
    test-parse-util.unit \
    test-parser.unit \
    test-reference-files.unit \
    test-stream.unit \
    test-tag.unit \
    test-tests.unit \
    test-time.unit \
    test-value.unit \
    test-value-util.unit \
    test-version.unit \
    test-yaml.unit

# run-dir is a helper for the shell tests, not a test itself, so it goes in
# check_PROGRAMS (built by `make check`) but not in TESTS.
check_PROGRAMS = $(unit_tests) run-dir

# Clear libasdf's logging environment variables so a developer's settings
# can't change test outcomes; tests that exercise them set them explicitly
AM_TESTS_ENVIRONMENT = unset ASDF_LOG_LEVEL ASDF_LOG_COLOR;
TESTS_ENVIRONMENT = top_builddir=$(top_builddir) top_srcdir=$(top_srcdir)

if UBSAN
# UBSan reports go to stderr, which munit captures and discards unless the test
# fails; halt_on_error turns a report into an abort so the report is surfaced.
# Override UBSAN_OPTIONS in the environment to change this, e.g. to collect
# every report rather than stopping at the first:
#   make check UBSAN_OPTIONS=print_stacktrace=1:log_path=$PWD/ubsan
TESTS_ENVIRONMENT += UBSAN_OPTIONS="$${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"
endif

if ASAN
if HOST_LINUX
# Suppress two distinct known upstream libfyaml bugs so genuine issues still
# surface (each sanitizer uses its own suppression-file syntax and env var):
#   - libfyaml.asan.supp: a heap-buffer-overflow in fy_node_get_path() (0.9.6)
#   - libfyaml.lsan.supp: a leak of a tag-token buffer on emit (<0.9)
# LeakSanitizer only runs on Linux, so this is gated on HOST_LINUX.
TESTS_ENVIRONMENT += \
    ASAN_OPTIONS="$${ASAN_OPTIONS:-detect_leaks=1:suppressions=$(abs_srcdir)/libfyaml.asan.supp}" \
    LSAN_OPTIONS="$${LSAN_OPTIONS:-suppressions=$(abs_srcdir)/libfyaml.lsan.supp}"
endif
endif

TESTS = $(unit_tests)

unit_test_base_cppflags = \
    -DREFERENCE_FILES_DIR=\"$(asdf_standard_dir)/reference_files\" \
    -DFIXTURES_DIR=\"$(abs_srcdir)/fixtures\" \
    -DTEMP_DIR=\"$(abs_builddir)/tmp\" \
    -D_GNU_SOURCE

unit_test_cppflags = \
    $(AM_CPPFLAGS) \
    $(unit_test_base_cppflags)

unit_test_cflags = \
    $(munit_cflags) $(FYAML_CFLAGS) $(STATGRAB_CFLAGS) $(LZ4_CFLAGS) $(CODE_COVERAGE_CFLAGS) $(ASDF_CFLAGS) \
    -fmacro-prefix-map=$(top_srcdir)/=
unit_test_ldflags =

if DEBUG
unit_test_cflags += -DMUNIT_NO_FORK
unit_test_ldflags += -rdynamic
endif

unit_test_ldflags += $(CODE_COVERAGE_LDFLAGS)
# STC is built with -fvisibility=hidden so that libasdf.so does not export its
# symbols (see third_party/Makefile.am), which means tests using STC types
# directly must link the convenience library themselves.  Tests linking
# libasdf_static.la instead already pick it up via its LIBADD.
unit_test_ldadd = $(munit_ldflags) $(top_builddir)/libasdf.la \
    $(top_builddir)/third_party/libstc.la $(ASDF_LIBS)

# Unit tests
check_LIBRARIES = libmunit.a
libmunit_a_SOURCES = util.c $(munit_dir)/munit.c
# util.c includes config.h, which pulls in the public asdf/config.h
libmunit_a_CPPFLAGS = -I$(top_srcdir)/include -I$(top_builddir)/include $(unit_test_base_cppflags)
libmunit_a_CFLAGS = $(unit_test_cflags) -w

# run-dir (shell test helper, not a test)
run_dir_SOURCES = run-dir.c
run_dir_CPPFLAGS = $(unit_test_cppflags)
run_dir_CFLAGS = $(unit_test_cflags)
run_dir_LDADD = $(munit_ldflags) $(ASDF_LIBS)

# test-block.unit
test_block_unit_SOURCES = test-block.c
test_block_unit_CPPFLAGS = $(unit_test_cppflags)
test_block_unit_CFLAGS = $(unit_test_cflags)
test_block_unit_LDFLAGS = $(unit_test_ldflags)
test_block_unit_LDADD = $(unit_test_ldadd)

# test-compression.unit
test_compression_unit_SOURCES = test-compression.c
test_compression_unit_CPPFLAGS = $(unit_test_cppflags)
test_compression_unit_CFLAGS = $(unit_test_cflags)
test_compression_unit_LDFLAGS = $(unit_test_ldflags)
test_compression_unit_LDADD = $(unit_test_ldadd)

# test-core-extensions.unit
test_core_extensions_unit_SOURCES = test-core-extensions.c
test_core_extensions_unit_CPPFLAGS = $(unit_test_cppflags)
test_core_extensions_unit_CFLAGS = $(unit_test_cflags)
test_core_extensions_unit_LDFLAGS = $(unit_test_ldflags)
test_core_extensions_unit_LDADD = $(unit_test_ldadd)

# test-emitter.unit
# Links against libasdf_static.la so that ASDF_LOCAL (hidden-visibility)
# emitter internals are accessible from the test binary.
test_emitter_unit_SOURCES = test-emitter.c
test_emitter_unit_CPPFLAGS = $(unit_test_cppflags)
test_emitter_unit_CFLAGS = $(unit_test_cflags)
test_emitter_unit_LDFLAGS = $(unit_test_ldflags)
test_emitter_unit_LDADD = libmunit.a $(top_builddir)/libasdf_static.la

# test-error.unit
test_error_unit_SOURCES = test-error.c
test_error_unit_CPPFLAGS = $(unit_test_cppflags)
test_error_unit_CFLAGS = $(unit_test_cflags)
test_error_unit_LDFLAGS = $(unit_test_ldflags)
test_error_unit_LDADD = $(unit_test_ldadd)

# test-event.unit
test_event_unit_SOURCES = test-event.c
test_event_unit_CPPFLAGS = $(unit_test_cppflags)
test_event_unit_CFLAGS = $(unit_test_cflags)
test_event_unit_LDFLAGS = $(unit_test_ldflags)
test_event_unit_LDADD = $(unit_test_ldadd)

# test-extension.unit
test_extension_unit_SOURCES = test-extension.c
test_extension_unit_CPPFLAGS = $(unit_test_cppflags)
test_extension_unit_CFLAGS = $(unit_test_cflags)
test_extension_unit_LDFLAGS = $(unit_test_ldflags)
test_extension_unit_LDADD = $(unit_test_ldadd)

# test-file.unit
test_file_unit_SOURCES = test-file.c
test_file_unit_CPPFLAGS = $(unit_test_cppflags)
test_file_unit_CFLAGS = $(unit_test_cflags)
test_file_unit_LDFLAGS = $(unit_test_ldflags)
test_file_unit_LDADD = $(unit_test_ldadd)

# test-log.unit
test_log_unit_SOURCES = test-log.c
test_log_unit_CPPFLAGS = $(unit_test_cppflags)
test_log_unit_CFLAGS = $(unit_test_cflags)
test_log_unit_LDFLAGS = $(unit_test_ldflags)
test_log_unit_LDADD = $(unit_test_ldadd)

# test-ndarray.unit
test_ndarray_unit_SOURCES = test-ndarray.c
test_ndarray_unit_CPPFLAGS = $(unit_test_cppflags)
test_ndarray_unit_CFLAGS = $(unit_test_cflags)
test_ndarray_unit_LDFLAGS = $(unit_test_ldflags)
test_ndarray_unit_LDADD = $(unit_test_ldadd)

# test-parser.unit
test_parser_unit_SOURCES = test-parser.c
test_parser_unit_CPPFLAGS = $(unit_test_cppflags)
test_parser_unit_CFLAGS = $(unit_test_cflags)
test_parser_unit_LDFLAGS = $(unit_test_ldflags)
test_parser_unit_LDADD = $(unit_test_ldadd)

# test-parse-util.unit
test_parse_util_unit_SOURCES = test-parse-util.c
test_parse_util_unit_CPPFLAGS = $(unit_test_cppflags)
test_parse_util_unit_CFLAGS = $(unit_test_cflags)
test_parse_util_unit_LDFLAGS = $(unit_test_ldflags)
test_parse_util_unit_LDADD = libmunit.a $(top_builddir)/libasdf_static.la

if HAVE_LINKER_WRAP
# test-malloc-fail.unit
# Links against libasdf_static.la, a static convenience archive of the full
# library built at the top level under HAVE_LINKER_WRAP.  Linking against a
# static archive (rather than the shared libasdf) lets the --wrap flags
# intercept malloc/calloc/strdup/strndup calls anywhere in the library, not
# just in a hand-maintained subset of translation units.
unit_tests += test-malloc-fail.unit
check_PROGRAMS += test-malloc-fail.unit
test_malloc_fail_unit_SOURCES = test-malloc-fail.c
test_malloc_fail_unit_CPPFLAGS = $(unit_test_cppflags)
test_malloc_fail_unit_CFLAGS = $(unit_test_cflags)
test_malloc_fail_unit_LDFLAGS = \
    $(unit_test_ldflags) \
    -Wl,--wrap=malloc,--wrap=calloc,--wrap=strdup,--wrap=strndup
test_malloc_fail_unit_LDADD = libmunit.a $(top_builddir)/libasdf_static.la
endif

# test-reference-files.unit
test_reference_files_unit_SOURCES = test-reference-files.c
test_reference_files_unit_CPPFLAGS = $(unit_test_cppflags)
test_reference_files_unit_CFLAGS = $(unit_test_cflags)
test_reference_files_unit_LDFLAGS = $(unit_test_ldflags)
test_reference_files_unit_LDADD = $(unit_test_ldadd)

# test-stream.unit
test_stream_unit_SOURCES = test-stream.c
test_stream_unit_CPPFLAGS = $(unit_test_cppflags)
test_stream_unit_CFLAGS = $(unit_test_cflags)
test_stream_unit_LDFLAGS = $(unit_test_ldflags)
test_stream_unit_LDADD = libmunit.a $(top_builddir)/libasdf_static.la

# test-tag.unit
test_tag_unit_SOURCES = test-tag.c
test_tag_unit_CPPFLAGS = $(unit_test_cppflags)
test_tag_unit_CFLAGS = $(unit_test_cflags)
test_tag_unit_LDFLAGS = $(unit_test_ldflags)
test_tag_unit_LDADD = $(unit_test_ldadd)

# test-tests.unit
test_tests_unit_SOURCES = test-tests.c
test_tests_unit_CPPFLAGS = $(unit_test_cppflags)
test_tests_unit_CFLAGS = $(unit_test_cflags)
test_tests_unit_LDFLAGS = $(unit_test_ldflags)
test_tests_unit_LDADD = libmunit.a $(STATGRAB_LIBS)

# test-time.unit
test_time_unit_SOURCES = test-time.c
test_time_unit_CPPFLAGS = $(unit_test_cppflags)
test_time_unit_CFLAGS = $(unit_test_cflags)
test_time_unit_LDFLAGS = $(unit_test_ldflags)
test_time_unit_LDADD = $(unit_test_ldadd)

# test-value.unit
test_value_unit_SOURCES = test-value.c
test_value_unit_CPPFLAGS = $(unit_test_cppflags)
test_value_unit_CFLAGS = $(unit_test_cflags)
test_value_unit_LDFLAGS = $(unit_test_ldflags)
test_value_unit_LDADD = $(unit_test_ldadd)

# test-value-util.unit
test_value_util_unit_SOURCES = \
    test-value-util.c \
    $(top_srcdir)/src/value_util.c \
    $(top_srcdir)/third_party/STC/src/cstr_core.c
test_value_util_unit_CPPFLAGS = $(unit_test_cppflags)
test_value_util_unit_CFLAGS = $(unit_test_cflags)
test_value_util_unit_LDFLAGS = $(unit_test_ldflags)
test_value_util_unit_LDADD = libmunit.a $(STATGRAB_LIBS)

# test-version.unit
test_version_unit_SOURCES = test-version.c
test_version_unit_CPPFLAGS = $(unit_test_cppflags)
test_version_unit_CFLAGS = $(unit_test_cflags)
test_version_unit_LDFLAGS = $(unit_test_ldflags)
test_version_unit_LDADD = $(unit_test_ldadd)

# test-yaml.unit
test_yaml_unit_SOURCES = \
    test-yaml.c \
    $(top_srcdir)/src/time/util.c \
    $(top_srcdir)/src/yaml.c
test_yaml_unit_CPPFLAGS = $(unit_test_cppflags)
test_yaml_unit_CFLAGS = $(unit_test_cflags)
test_yaml_unit_LDFLAGS = $(unit_test_ldflags)
test_yaml_unit_LDADD = $(unit_test_ldadd)


asdf_public_headers = \
    $(wildcard $(top_srcdir)/include/asdf/*.h) \
    $(wildcard $(top_srcdir)/include/asdf/core/*.h)



# Shell tests
TOOL_TESTS = test-events.sh test-info.sh

if HAVE_MD5
    TOOL_TESTS += test-verify-checksums.sh
endif

if ASDF_BUILD_TOOL
TESTS += $(TOOL_TESTS)
else
$(warning Skipping running asdf command-line tests; make sure to run ./configure --enable-tool; make to build the tool)
endif

QUIET_OUT = $(if $(filter 1,$(V)),, > /dev/null)


# Regression test that the vendored STC (and anything else statically linked
# into libasdf) does not leak its symbols into libasdf's dynamic symbol table.
# Unlike the tests above it does not need the `asdf` command-line tool.
TESTS += test-symbol-leakage.sh


# Regression test that the ABI has not changed without the interface version
# and the committed baseline moving with it.  Like the test above it needs no
# `asdf` tool, but it does need libabigail and a build carrying debug info;
# it skips otherwise, so at least one CI target must build with -g.
TESTS += test-abi.sh


# Test headers on C++
cpp_header_test = $(builddir)/test-cpp-headers.cpp
# Generate the C++ header test file
$(cpp_header_test): $(asdf_public_headers) $(srcdir)/scripts/generate_test_cpp_headers.sh
	$(AM_V_at)$(srcdir)/scripts/generate_test_cpp_headers.sh \
	    $(top_srcdir)/include $@ $(asdf_public_headers) \
	    $(QUIET_OUT)

test-cpp-headers$(EXEEXT): $(cpp_header_test) $(top_builddir)/libasdf.la
	$(AM_V_at)$(LIBTOOL) --mode=link $(CXX) -std=c++17 -I$(top_srcdir)/include \
	    -I$(top_builddir)/include \
	    $(ASDF_LDFLAGS) $(unit_test_ldflags) $(LDFLAGS) \
	    $(cpp_header_test) $(top_builddir)/libasdf.la $(ASDF_LIBS) \
	    -o $@ $(QUIET_OUT)

TESTS += test-cpp-headers
CLEANFILES = test-cpp-headers.cpp test-cpp-headers$(EXEEXT)


# Check examples in the documentation
if HAVE_PYTHON
DOC_EXAMPLES_DIR = $(builddir)/doc_examples
# Documentation files containing example programs
DOC_EXAMPLE_FILES = \
    $(top_srcdir)/README.rst \
    $(top_srcdir)/docs/usage/examples.rst \
    $(top_srcdir)/docs/usage/writing.rst

DOC_EXAMPLE_DEPS = \
    $(DOC_EXAMPLE_FILES) \
    $(srcdir)/scripts/extract_doc_examples.py \
    $(top_builddir)/libasdf.la

TESTS += $(DOC_EXAMPLES_DIR)/test-doc-examples.sh


$(DOC_EXAMPLES_DIR)/test-doc-examples.sh: $(DOC_EXAMPLE_DEPS)
	$(AM_V_at)$(PYTHON3) $(srcdir)/scripts/extract_doc_examples.py \
	  $(DOC_EXAMPLE_FILES) \
	  --out-dir $(DOC_EXAMPLES_DIR) \
	  --fixtures-dir $(srcdir)/fixtures $(QUIET_OUT)
	$(AM_V_at)for f in $(DOC_EXAMPLES_DIR)/*.c; do \
	    exe=$${f%.c}; \
	    $(LIBTOOL) --mode=link $(CC) $(ASDF_CFLAGS) -I$(top_srcdir)/include \
	      -I$(top_builddir)/include \
	      $(ASDF_LDFLAGS) $(unit_test_ldflags) $(LDFLAGS) \
	      $$f $(top_builddir)/libasdf.la $(ASDF_LIBS) \
	      -o $$exe $(QUIET_OUT); \
	done

endif

AUTOMAKE_OPTIONS = parallel-tests

# CMake-related files to include in the distribution
CMAKE_DIST = CMakeLists.txt
EXTRA_DIST = $(TOOL_TESTS) $(CMAKE_DIST)
EXTRA_DIST += \
    fixtures/255.asdf \
    fixtures/255-2-blocks.asdf \
    fixtures/255-block-no-index.asdf \
    fixtures/255-invalid-checksum.asdf \
    fixtures/255-no-newline-before-tree.asdf \
    fixtures/255-no-tree-padding-after-header.asdf \
    fixtures/255-no-tree.asdf \
    fixtures/255-out.asdf \
    fixtures/255-padding-after-header.asdf \
    fixtures/255-padding-after-tree.asdf \
    fixtures/alias-cycle.asdf \
    fixtures/alias-expansion.asdf \
    fixtures/anchors.asdf \
    fixtures/byteorder.asdf \
    fixtures/compressed.asdf \
    fixtures/compressed-asdf-5.4.asdf \
    fixtures/cube.asdf \
    fixtures/custom-tag-handle.asdf \
    fixtures/datatypes.asdf \
    fixtures/datatypes-out.asdf \
    fixtures/events/basic.events.txt \
    fixtures/events/basic.log \
    fixtures/events/complex.events.txt \
    fixtures/events/compressed.events.txt \
    fixtures/events/int.events.txt \
    fixtures/extension-metadata-with-package.asdf \
    fixtures/info/alias-cycle.info.txt \
    fixtures/info/alias-expansion.info.txt \
    fixtures/info/anchor.info.txt \
    fixtures/info/ascii.info.txt \
    fixtures/info/basic.info.txt \
    fixtures/info/complex.info.txt \
    fixtures/info/compressed.info.txt \
    fixtures/info/endian.info.txt \
    fixtures/info/exploded0000.info.txt \
    fixtures/info/exploded.info.txt \
    fixtures/info/float.info.txt \
    fixtures/info/int.info.txt \
    fixtures/info/roman_l2_wcs.info.txt \
    fixtures/info/scalars.info.txt \
    fixtures/info/shared.info.txt \
    fixtures/info/stream.info.txt \
    fixtures/info/structured.info.txt \
    fixtures/info/unicode_bmp.info.txt \
    fixtures/info/unicode_spp.info.txt \
    fixtures/issue-204.asdf \
    fixtures/lz4-blocks.asdf \
    fixtures/multi-block.asdf \
    fixtures/multiple_hdu.asdf \
    fixtures/nested.asdf \
    fixtures/ndarray-inline.asdf \
    fixtures/ndarray-size-overflow.asdf \
    fixtures/ndarray-out.asdf \
    fixtures/numeric.asdf \
    fixtures/offset.asdf \
    fixtures/parse-minimal.asdf \
    fixtures/parse-minimal-empty-tree.asdf \
    fixtures/parse-minimal-extra-comment.asdf \
    fixtures/parse-unsupported-directive.asdf \
    fixtures/roman_l2_wcs.asdf \
    fixtures/roman_wcs.asdf \
    fixtures/scalars.asdf \
    fixtures/scalars-out.asdf \
    fixtures/strides.asdf \
    fixtures/tagged-scalars.asdf \
    fixtures/test-write-file.asdf \
    fixtures/tiles.asdf \
    fixtures/time.asdf \
    fixtures/timestamps.asdf \
    fixtures/trivial-extension.asdf \
    fixtures/value-types.asdf \
    fixtures/verify-checksums/255-2-blocks.verify-checksums.txt \
    fixtures/verify-checksums/255-invalid-checksum.verify-checksums.txt \
    fixtures/verify-checksums/compressed.verify-checksums.txt \
    libfyaml.asan.supp \
    libfyaml.lsan.supp \
    munit/COPYING \
    munit/munit.c \
    munit/munit.h \
    munit.h \
    scripts/extract_doc_examples.py \
    scripts/generate_test_cpp_headers.sh \
    shell-test.sh \
    test-abi.sh \
    test-symbol-leakage.sh \
    util.h \
    $(top_srcdir)/docs/usage/writing.rst


# Bit of a hack to make syncing the submodule a prerequisite to make check
check-am: $(submodules)

# Clean up temp files from tests
distclean-local:
	rm -rf $(builddir)/tmp
	rm -rf $(srcdir)/doc_examples
	rm -rf $(builddir)/doc_examples

# Rewrite the committed ABI baseline.  Deliberately separate from
# update-fixtures: rewriting the ABI baseline is a decision, not a chore, and
# should not ride along with regenerating CLI golden output.
update-abi:
	top_srcdir=$(abs_top_srcdir) top_builddir=$(abs_top_builddir) \
	    $(srcdir)/test-abi.sh --update

.PHONY: update-abi

update-fixtures:
	top_srcdir=$(top_srcdir) srcdir=$(srcdir) $(srcdir)/test-events.sh --update
	top_srcdir=$(top_srcdir) srcdir=$(srcdir) $(srcdir)/test-info.sh --update
	top_srcdir=$(top_srcdir) srcdir=$(srcdir) $(srcdir)/test-verify-checksums.sh --update
