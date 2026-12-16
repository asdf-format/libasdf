#pragma once

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#include "asdf/extension.h"
#include "asdf/value.h" // IWYU pragma: export

#include "file.h"
#include "util.h"


typedef struct {
    const asdf_extension_t *ext;
    const void *object;
} asdf_extension_value_t;


typedef struct asdf_value {
    asdf_file_t *file;
    asdf_value_type_t type;
    /** Preserve the underling YAML type even after type inference; see #75 */
    asdf_value_type_t raw_type;
    asdf_value_err_t err;
    struct fy_node *node;
    const char *tag;
    bool shallow;
    bool explicit_tag_checked;
    bool extension_checked;
    union {
        bool b;
        int64_t i;
        uint64_t u;
        double d;
        asdf_extension_value_t *ext;
    } scalar;
    const char *path;
    asdf_yaml_node_style_t style;
} asdf_value_t;


typedef struct asdf_mapping {
    asdf_value_t value;
} asdf_mapping_t;


typedef struct asdf_mapping_iter_impl {
    /** Must first member -- cast to/from asdf_mapping_iter_t * is valid */
    asdf_mapping_iter_t pub;
    asdf_mapping_t *mapping;
    void *fy_iter;
    bool reverse;
} asdf_mapping_iter_impl_t;


typedef struct asdf_sequence {
    asdf_value_t value;
} asdf_sequence_t;


typedef struct asdf_sequence_iter_impl {
    /** Must first member -- cast to/from asdf_sequence_iter_t * is valid */
    asdf_sequence_iter_t pub;
    asdf_sequence_t *sequence;
    void *fy_iter;
    bool reverse;
} asdf_sequence_iter_impl_t;


typedef struct asdf_container_iter_impl {
    /** Must first member -- cast to/from asdf_container_iter_t * is valid */
    asdf_container_iter_t pub;
    asdf_value_t *container;
    bool is_mapping;
    union {
        asdf_mapping_iter_t *mapping;
        asdf_sequence_iter_t *sequence;
    } iter;
} asdf_container_iter_impl_t;


ASDF_LOCAL asdf_value_t *asdf_value_create(asdf_file_t *file, struct fy_node *node);


typedef struct asdf_find_frame {
    asdf_value_t *container;
    bool owns_container;
    bool visited;
    bool is_mapping;
    ssize_t depth;
    asdf_container_iter_t *iter;
} asdf_find_frame_t;


typedef struct asdf_find_iter_impl {
    /** Must first member -- cast to/from asdf_find_iter_t * is valid */
    asdf_find_iter_t pub;
    asdf_value_pred_t pred;
    bool depth_first;
    asdf_value_pred_t descend_pred;
    ssize_t max_depth;
    asdf_find_frame_t *frames;
    size_t frame_count;
    size_t frame_cap;
} asdf_find_iter_impl_t;


/**
 * Functions pertaining to creating / writing values (specifically for
 * building scalar nodes)
 */
ASDF_LOCAL struct fy_node *asdf_node_of_string(
    struct fy_document *doc, const char *str, size_t len);
ASDF_LOCAL struct fy_node *asdf_node_of_string0(struct fy_document *doc, const char *str);

/**
 * Create a value from scalar text emitted verbatim in plain style
 *
 * Unlike `asdf_value_of_string`, the text is never quoted, so its type is
 * resolved from the text when read back.  This is for writing numbers whose
 * exact original text must be preserved.
 */
ASDF_LOCAL asdf_value_t *asdf_value_of_plain_scalar(asdf_file_t *file, const char *str);


static inline struct fy_node *asdf_node_of_bool(struct fy_document *doc, bool val) {
    return fy_node_create_scalarf(doc, "%s", val ? "true" : "false");
}


static inline struct fy_node *asdf_node_of_null(struct fy_document *doc) {
    return fy_node_create_scalarf(doc, "%s", "null");
}


/** Helper macro to produce asdf_node_of_<typ> functions for different scalar types */
#define ASDF_NODE_OF_VALUE_TYPE(typ, value_type, fmt) \
    static inline struct fy_node *asdf_node_of_##typ(struct fy_document *doc, value_type val) { \
        return fy_node_create_scalarf((doc), (fmt), (val)); \
    }


ASDF_NODE_OF_VALUE_TYPE(int8, int8_t, "%" PRIi8)
ASDF_NODE_OF_VALUE_TYPE(int16, int16_t, "%" PRIi16)
ASDF_NODE_OF_VALUE_TYPE(int32, int32_t, "%" PRIi32)
ASDF_NODE_OF_VALUE_TYPE(int64, int64_t, "%" PRIi64)
ASDF_NODE_OF_VALUE_TYPE(uint8, uint8_t, "%" PRIu8)
ASDF_NODE_OF_VALUE_TYPE(uint16, uint16_t, "%" PRIu16)
ASDF_NODE_OF_VALUE_TYPE(uint32, uint32_t, "%" PRIu32)
ASDF_NODE_OF_VALUE_TYPE(uint64, uint64_t, "%" PRIu64)

/** Floats are emitted using `asdf_yaml_format_float` */
ASDF_LOCAL struct fy_node *asdf_node_of_float(struct fy_document *doc, float val);
ASDF_LOCAL struct fy_node *asdf_node_of_double(struct fy_document *doc, double val);

/* This looks a little different from the other ``asdf_node_of_`` since it
 * returns an asdf_value_err_t rather than an ``fy_node *`` directly.
 *
 * This might have been a better interface for the others as well, since
 * one might want to express different errors if the value can't be represented
 * in YAML.  That just hasn't been as much an issue until adding timestamp.
 */
ASDF_LOCAL asdf_value_err_t
asdf_node_of_timestamp(struct fy_document *doc, const asdf_timestamp_t *val, struct fy_node **out);

/**
 * Utility to wrap empty container value workaround
 */
ASDF_LOCAL struct fy_node *asdf_value_normalize_node(asdf_value_t *value);

/**
 * Additional internal functions not yet exposed in the public API
 */
/* Not sure I want asdf_mapping_update_ex public yet; right now it only takes a 'prepend' flag
 * but I'm thinking it might want to take a more extended flag set for other options */
ASDF_LOCAL asdf_value_err_t
asdf_mapping_update_ex(asdf_mapping_t *mapping, asdf_mapping_t *update, bool prepend);
ASDF_LOCAL asdf_value_t *asdf_value_copy_deep(asdf_value_t *value);
ASDF_LOCAL asdf_value_err_t asdf_node_insert_at(
    struct fy_document *doc, const char *path, struct fy_node *node, bool materialize);
