#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error.h"
#include "file.h"
#include "log.h"
#include "time/util.h"
#include "util.h"
#include "value.h"
#include "value_util.h"
#include "yaml.h"


static asdf_value_type_t asdf_value_type_from_node(struct fy_node *node) {
    assert(node);
    enum fy_node_type node_type = fy_node_get_type(node);
    switch (node_type) {
    case FYNT_SCALAR:
        return ASDF_VALUE_SCALAR;
    case FYNT_MAPPING:
        return ASDF_VALUE_MAPPING;
    case FYNT_SEQUENCE:
        return ASDF_VALUE_SEQUENCE;
    default:
        UNREACHABLE();
    }
}


/**
 * Internal asdf_value_create that also takes the value's parent value
 *
 * This is needed to work around issues with value path resolution discussed
 * in #69.  This workaround is hopefully not permanent; I need to think of a
 * better solution to the problem.
 */
static asdf_value_t *asdf_value_create_ex(
    asdf_file_t *file, struct fy_node *node, asdf_value_t *parent, const char *key, int index) {
    assert(node);
    asdf_value_t *value = calloc(1, sizeof(asdf_value_t));
    char *path = NULL;

    if (!value) {
        ASDF_ERROR_OOM(file);
        return NULL;
    }

    if (parent && parent->path) {
        if (key) {
            if (asprintf(&path, "%s/%s", parent->path, key) == -1) {
                ASDF_LOG(file, ASDF_LOG_WARN, "failure to build value path for %s (OOM?)", key);
            }
        } else if (index >= 0) {
            if (asprintf(&path, "%s/%d", parent->path, index) == -1) {
                ASDF_LOG(file, ASDF_LOG_WARN, "failure to build value path for %d (OOM?)", index);
            }
        }
    }

    // Check if the node is an alias -- if so resolve it immediately
    // More fine-grained control over aliases isn't supported yet so for now
    // we just treat them transparently
    if (fy_node_is_alias(node)) {
#ifdef ASDF_LOG_ENABLED
        const char *anchor = fy_node_get_scalar0(node);
        char *value_path = path ? path : fy_node_get_path(node);
        ASDF_LOG(file, ASDF_LOG_DEBUG, "value at %s is an alias for %s", value_path, anchor);

        if (!path)
            free(value_path);
#endif
        node = fy_node_resolve_alias(node);

        if (!node) {
            // May be null if the node led to a graph cycle, but not clear if we
            // can distinguish that case from a genuine OOM
            ASDF_ERROR_OOM(file);
            free(value);
            return NULL;
        }
    }

    value->file = file;
    value->type = asdf_value_type_from_node(node);
    value->raw_type = value->type;
    value->err = ASDF_VALUE_ERR_UNKNOWN;
    value->node = node;
    value->tag = NULL;
    value->shallow = false;
    value->explicit_tag_checked = false;
    value->extension_checked = false;
    value->path = path;
    return value;
}


/* TODO: Create or return from a freelist that lives on the file */
asdf_value_t *asdf_value_create(asdf_file_t *file, struct fy_node *node) {
    return asdf_value_create_ex(file, node, NULL, NULL, -1);
}


/**
 * Helper to check if a node is the root node of the document it belongs to (if any)
 *
 * Note, this does not include copies of the original root node.  This is effectively equivalent
 * to checking ``node == node->fyd->root``.
 */
static bool is_root_node(struct fy_node *node) {
    if (!node)
        return false;

    struct fy_document *doc = fy_node_document(node);
    return doc && fy_document_root(doc) == node;
}


void asdf_value_destroy(asdf_value_t *value) {
    if (!value)
        return;

    // nodes still attached to a document should not be manually freed
    // Have to include a check if it's the root node as well; it should not be freed
    // see https://github.com/pantoniou/libfyaml/issues/143
    if (!value->shallow && (!(fy_node_is_attached(value->node) || is_root_node(value->node))))
        fy_node_free(value->node);

    free((char *)value->path);
    free((char *)value->tag);

    // Free the extension data
    // The extension object itself must be freed by the user for now, which is less than ideal.
    // In #34 let's consider some kind of reference counting mechanism for them.
    if (ASDF_VALUE_EXTENSION == value->type) {
        asdf_extension_value_t *extval = value->scalar.ext;
        free(extval);
    }

    ZERO_MEMORY(value, sizeof(asdf_value_t));
    free(value);
}


static asdf_value_t *asdf_value_copy_impl(asdf_value_t *value, bool raw_shallow) {

    if (!value)
        return NULL;

    asdf_value_t *new_value = malloc(sizeof(asdf_value_t));

    if (!new_value) {
        ASDF_ERROR_OOM(value->file);
        return NULL;
    }

    struct fy_document *tree = asdf_file_tree_document(value->file);
    struct fy_node *new_node = NULL;

    new_value->file = value->file;

    if (value->tag)
        new_value->tag = strdup(value->tag);
    else
        new_value->tag = NULL;

    new_value->explicit_tag_checked = value->explicit_tag_checked;

    if (value->path)
        new_value->path = strdup(value->path);
    else
        // We must look up the full path of the node to store on the copy or
        // else it will be lost; see issue #69
        new_value->path = fy_node_get_path(value->node);

    if (raw_shallow) {
        new_value->node = value->node;
        new_value->type = value->raw_type;
        new_value->raw_type = value->raw_type;
        new_value->err = ASDF_VALUE_ERR_UNKNOWN;
        new_value->extension_checked = true;
        new_value->scalar.ext = NULL;
        new_value->shallow = true;
    } else {
        new_node = fy_node_copy(tree, value->node);

        if (!new_node) {
            free(new_value);
            ASDF_ERROR_OOM(value->file);
            return NULL;
        }

        new_value->node = new_node;
        new_value->type = asdf_value_type_from_node(new_node);
        new_value->raw_type = new_value->type;
        new_value->err = ASDF_VALUE_ERR_UNKNOWN;
        new_value->extension_checked = false;
        new_value->scalar.ext = NULL;
        new_value->shallow = false;
    }

    return new_value;
}


/* Shallow copy that preserves all type information from the source value
 *
 * Only valid for nodes that are attached to a document (where the document owns
 * the fy_node); fy_node_free() is a no-op on attached nodes so the shallow
 * reference is always safe.
 *
 * Unlike asdf_value_copy_impl(value, true) ("raw shallow"), this preserves the
 * computed type, extension type information, and scalar cache so the copy is
 * immediately usable without re-inferring anything.  Extension values get a new
 * ext wrapper struct that shares the already-deserialized object pointer; only
 * the wrapper is freed on destroy, not the object itself (consistent with the
 * normal ownership rules for extension objects).
 *
 * .. todo::
 *
 *   Merge this into asdf_value_copy_impl
 */
static asdf_value_t *asdf_value_copy_shallow(asdf_value_t *value) {
    if (!value)
        return NULL;

    asdf_value_t *new_value = malloc(sizeof(asdf_value_t));
    if (!new_value) {
        ASDF_ERROR_OOM(value->file);
        return NULL;
    }

    new_value->file = value->file;
    new_value->node = value->node;
    new_value->type = value->type;
    new_value->raw_type = value->raw_type;
    new_value->err = value->err;
    new_value->shallow = true;
    new_value->explicit_tag_checked = value->explicit_tag_checked;
    new_value->extension_checked = value->extension_checked;
    new_value->tag = value->tag ? strdup(value->tag) : NULL;
    new_value->path = value->path ? strdup(value->path) : fy_node_get_path(value->node);

    if (value->type == ASDF_VALUE_EXTENSION && value->scalar.ext) {
        asdf_extension_value_t *new_ext = malloc(sizeof(asdf_extension_value_t));
        if (!new_ext) {
            free((char *)new_value->path);
            free((char *)new_value->tag);
            free(new_value);
            ASDF_ERROR_OOM(value->file);
            return NULL;
        }
        *new_ext = *value->scalar.ext;
        new_value->scalar.ext = new_ext;
    } else {
        new_value->scalar = value->scalar;
    }

    return new_value;
}


asdf_value_t *asdf_value_copy(asdf_value_t *value) {
    if (!value)
        return NULL;

    // For nodes owned by a document (attached or document root), use a shallow
    // copy: the document manages the fy_node lifetime, fy_node_free() is a
    // no-op, and avoiding a full deep copy prevents failures on deeply nested
    // structures (libfyaml has a hard limit on recursive copy depth).
    if (value->node && (fy_node_is_attached(value->node) || is_root_node(value->node)))
        return asdf_value_copy_shallow(value);

    return asdf_value_copy_impl(value, false);
}


// Deep-copy variant for when an independent (detached) copy is truly needed,
// e.g. when moving a value from one document/container into another.
asdf_value_t *asdf_value_copy_deep(asdf_value_t *value) {
    return asdf_value_copy_impl(value, false);
}


const char *asdf_value_path(asdf_value_t *value) {
    if (!value)
        return NULL;

    if (NULL == value->path) {
        // Get the path and memoize it; it can be freed when the value is freed
        value->path = fy_node_get_path(value->node);
    }

    return value->path;
}


asdf_value_t *asdf_value_parent(asdf_value_t *value) {
    if (UNLIKELY(!value))
        return NULL;

    struct fy_node *parent = fy_node_get_parent(value->node);

    if (!parent)
        return NULL;

    return asdf_value_create(value->file, parent);
}


const char *asdf_value_tag(asdf_value_t *value) {
    if (!value)
        return NULL;

    if (!value->explicit_tag_checked) {
        // Get the tag and memoize it; it can be freed when the value is freed
        size_t tag_len = 0;
        const char *maybe_tag = fy_node_get_tag(value->node, &tag_len);

        if (maybe_tag)
            value->tag = strndup(maybe_tag, tag_len);

        value->explicit_tag_checked = true;
    }

    return value->tag;
}


asdf_file_t *asdf_value_file(asdf_value_t *value) {
    return value->file;
}


/* Mapping functions */
bool asdf_value_is_mapping(asdf_value_t *value) {
    return value->raw_type == ASDF_VALUE_MAPPING;
}


int asdf_mapping_size(asdf_mapping_t *mapping) {
    if (UNLIKELY(!mapping) || !asdf_value_is_mapping(&mapping->value))
        return -1;

    return fy_node_mapping_item_count(mapping->value.node);
}


asdf_value_t *asdf_mapping_get(asdf_mapping_t *mapping, const char *key) {
    if (mapping->value.raw_type != ASDF_VALUE_MAPPING) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            mapping->value.file,
            ASDF_LOG_WARN,
            "%s is not a mapping",
            asdf_value_path(&mapping->value));
#endif
        return NULL;
    }

    struct fy_node *node = fy_node_mapping_lookup_value_by_simple_key(mapping->value.node, key, -1);

    if (!node)
        return NULL;

    return asdf_value_create_ex(mapping->value.file, node, &mapping->value, key, -1);
}


asdf_value_err_t asdf_value_as_mapping(asdf_value_t *value, asdf_mapping_t **out) {
    if (!value)
        return ASDF_VALUE_ERR_UNKNOWN;

    if (value->raw_type != ASDF_VALUE_MAPPING)
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    if (LIKELY(out))
        *out = (asdf_mapping_t *)value;

    return ASDF_VALUE_OK;
}


asdf_value_t *asdf_value_of_mapping(asdf_mapping_t *mapping) {
    return mapping ? &mapping->value : NULL;
}


asdf_mapping_t *asdf_mapping_create(asdf_file_t *file) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return NULL;

    struct fy_node *mapping = fy_node_create_mapping(tree);

    if (!mapping) {
        ASDF_ERROR_OOM(file);
        return NULL;
    }

    return (asdf_mapping_t *)asdf_value_create(file, mapping);
}


/**
 * Currently can only be used on mappings and sequences
 *
 * For strings we may also want an equivalent for rendering to a specific
 * string node style.
 *
 * This takes a very long way around achieving the desired effect--it renders
 * the node to a string using the desired style, then re-parses the entire
 * node, so not terribly efficient e.g. for large sequences.  This is an
 * end-run around the currenly missing feature in libfyaml of allowing to set
 * the desired style on a node.  See
 * https://github.com/pantoniou/libfyaml/pull/78
 *
 * TODO: If that is ever fixed we can do away with this hack.
 */
static void asdf_value_set_style(asdf_value_t *value, asdf_yaml_node_style_t style) {
    asdf_yaml_node_style_t current_style = value->style;

    // By default all container types are rendered in block style, so unless
    // the node has been explicitly set to flow style at some point we don't
    // need to do anything
    if ((style == current_style) ||
        (style == ASDF_YAML_NODE_STYLE_BLOCK && current_style != ASDF_YAML_NODE_STYLE_FLOW))
        return;

    struct fy_document *tree = asdf_file_tree_document(value->file);
    struct fy_node *node = asdf_yaml_node_set_style(tree, value->node, style);

    if (!node) {
        ASDF_ERROR_OOM(value->file);
        return;
    }

    // Free the old node as we are now replacing it
    fy_node_free(value->node);
    value->node = node;
}


struct fy_node *asdf_value_normalize_node(asdf_value_t *value) {
    struct fy_node *node = value->node;

    if (!node)
        return node;

    struct fy_document *tree = asdf_file_tree_document(value->file);

    // Workaround to weird/annoying default behavior of libfyaml: when using
    // FYECF_MODE_MANUAL, if a mapping or sequence is empty it doesn't render
    // anything for the node, just a blank (resulting in a null value)
    // In a way this is "prettier" but can break the structure of the file in
    // subtle, unintended ways.  Here I think explicit is better than implict
    if ((value->raw_type == ASDF_VALUE_MAPPING && fy_node_mapping_is_empty(node)) ||
        (value->type == ASDF_VALUE_SEQUENCE && fy_node_sequence_is_empty(node))) {
        node = asdf_yaml_node_set_style(tree, node, ASDF_YAML_NODE_STYLE_FLOW);
        fy_node_free(value->node);
        value->node = node;
    }

    return node;
}


void asdf_mapping_set_style(asdf_mapping_t *mapping, asdf_yaml_node_style_t style) {
    asdf_value_set_style(&mapping->value, style);
}


asdf_mapping_t *asdf_mapping_copy(asdf_mapping_t *mapping) {
    asdf_value_t *copy = asdf_value_copy_deep(&mapping->value);
    return (asdf_mapping_t *)copy;
}


void asdf_mapping_destroy(asdf_mapping_t *mapping) {
    if (UNLIKELY(!mapping))
        return;

    asdf_value_destroy(&mapping->value);
}


/** Helper for asdf_mapping_set_* methods */
static inline asdf_value_err_t asdf_mapping_set_node_ex(
    asdf_mapping_t *mapping, const char *key, struct fy_node *value, bool prepend) {
    if (!mapping)
        return ASDF_VALUE_ERR_UNKNOWN;

    if (!value)
        return ASDF_VALUE_ERR_OOM;

    struct fy_document *tree = asdf_file_tree_document(mapping->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *key_node = asdf_node_of_string0(tree, key);
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(mapping->value.node, key_node);

    // If the key already exists in the mapping, replace its value
    if (pair) {
        fy_node_free(key_node);

        if (fy_node_pair_set_value(pair, value) != 0) {
            return ASDF_VALUE_ERR_OOM;
        }
    } else if (prepend) {
        if (fy_node_mapping_prepend(mapping->value.node, key_node, value) != 0) {
            fy_node_free(key_node);
            return ASDF_VALUE_ERR_OOM;
        }
    } else {
        if (fy_node_mapping_append(mapping->value.node, key_node, value) != 0) {
            fy_node_free(key_node);
            return ASDF_VALUE_ERR_OOM;
        }
    }

    return ASDF_VALUE_OK;
}


static inline asdf_value_err_t asdf_mapping_set_node(
    asdf_mapping_t *mapping, const char *key, struct fy_node *value) {
    return asdf_mapping_set_node_ex(mapping, key, value, false);
}


asdf_value_err_t asdf_mapping_set_string(
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    asdf_mapping_t *mapping,
    const char *key,
    const char *str,
    size_t len) {

    struct fy_document *tree = asdf_file_tree_document(mapping->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    return asdf_mapping_set_node(mapping, key, asdf_node_of_string(tree, str, len));
}


asdf_value_err_t asdf_mapping_set_string0(
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    asdf_mapping_t *mapping,
    const char *key,
    const char *str) {
    struct fy_document *tree = asdf_file_tree_document(mapping->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    return asdf_mapping_set_node(mapping, key, asdf_node_of_string0(tree, str));
}


asdf_value_err_t asdf_mapping_set_null(asdf_mapping_t *mapping, const char *key) {
    struct fy_document *tree = asdf_file_tree_document(mapping->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    return asdf_mapping_set_node(mapping, key, asdf_node_of_null(tree));
}


/** Other scalar setters for mappings */
#define ASDF_MAPPING_SET_TYPE(type) \
    asdf_value_err_t asdf_mapping_set_##type( \
        asdf_mapping_t *mapping, const char *key, type value) { \
        struct fy_document *tree = asdf_file_tree_document(mapping->value.file); \
        if (!tree) \
            return ASDF_VALUE_ERR_OOM; \
        return asdf_mapping_set_node(mapping, key, asdf_node_of_##type(tree, value)); \
    }


#define ASDF_MAPPING_SET_INT_TYPE(type) \
    asdf_value_err_t asdf_mapping_set_##type( \
        asdf_mapping_t *mapping, const char *key, type##_t value) { \
        struct fy_document *tree = asdf_file_tree_document(mapping->value.file); \
        if (!tree) \
            return ASDF_VALUE_ERR_OOM; \
        return asdf_mapping_set_node(mapping, key, asdf_node_of_##type(tree, value)); \
    }


static asdf_value_err_t asdf_mapping_set_ex(
    asdf_mapping_t *mapping, const char *key, asdf_value_t *value, bool prepend) {
    asdf_value_err_t err = asdf_mapping_set_node_ex(
        mapping, key, asdf_value_normalize_node(value), prepend);
    /* fy_node_mapping_append implicitly frees the original node, so here set it
     * to null to avoid double-freeing it and then just destroy the asdf_value_t */
    value->node = NULL;
    asdf_value_destroy(value);
    return err;
}


asdf_value_err_t asdf_mapping_set(asdf_mapping_t *mapping, const char *key, asdf_value_t *value) {
    return asdf_mapping_set_ex(mapping, key, value, false);
}


#define ASDF_MAPPING_SET_CONTAINER_TYPE(type) \
    asdf_value_err_t asdf_mapping_set_##type( \
        asdf_mapping_t *mapping, const char *key, asdf_##type##_t *value) { \
        return asdf_mapping_set(mapping, key, &value->value); \
    }


ASDF_MAPPING_SET_TYPE(bool);
ASDF_MAPPING_SET_INT_TYPE(int8);
ASDF_MAPPING_SET_INT_TYPE(int16);
ASDF_MAPPING_SET_INT_TYPE(int32);
ASDF_MAPPING_SET_INT_TYPE(int64);
ASDF_MAPPING_SET_INT_TYPE(uint8);
ASDF_MAPPING_SET_INT_TYPE(uint16);
ASDF_MAPPING_SET_INT_TYPE(uint32);
ASDF_MAPPING_SET_INT_TYPE(uint64);
ASDF_MAPPING_SET_TYPE(float);
ASDF_MAPPING_SET_TYPE(double);

// Could be useful to have a helper like ASDF_MAPPING_SET_TYPE for scalar
// types from pointers like asdf_timestamp_t or char *; for now though there
// are only a small number of cases, so the duplication is minimal.
asdf_value_err_t asdf_mapping_set_timestamp(
    asdf_mapping_t *mapping, const char *key, const asdf_timestamp_t *value) {
    struct fy_node *node = NULL;
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;

    if (UNLIKELY(!mapping))
        return err;

    err = asdf_node_of_timestamp(asdf_file_tree_document(mapping->value.file), value, &node);

    if (err != ASDF_VALUE_OK)
        return err;

    return asdf_mapping_set_node(mapping, key, node);
}

ASDF_MAPPING_SET_CONTAINER_TYPE(mapping);
ASDF_MAPPING_SET_CONTAINER_TYPE(sequence);


static asdf_mapping_iter_t *asdf_mapping_iter_init_ex(asdf_mapping_t *mapping, bool reverse) {
    asdf_mapping_iter_impl_t *impl = calloc(1, sizeof(asdf_mapping_iter_impl_t));

    if (!impl) {
        ASDF_ERROR_OOM(mapping->value.file);
        return NULL;
    }

    impl->mapping = mapping;
    impl->reverse = reverse;
    return (asdf_mapping_iter_t *)impl;
}


asdf_mapping_iter_t *asdf_mapping_iter_init(asdf_mapping_t *mapping) {
    return asdf_mapping_iter_init_ex(mapping, false);
}


asdf_mapping_iter_t *asdf_mapping_reverse_iter_init(asdf_mapping_t *mapping) {
    return asdf_mapping_iter_init_ex(mapping, true);
}


void asdf_mapping_iter_destroy(asdf_mapping_iter_t *iter) {
    if (!iter)
        return;

    asdf_mapping_iter_impl_t *impl = (asdf_mapping_iter_impl_t *)iter;
    asdf_value_destroy(impl->pub.value);
    free(impl);
}


bool asdf_mapping_iter_next(asdf_mapping_iter_t **iter_ptr) {
    if (!iter_ptr || !*iter_ptr)
        return false;

    asdf_mapping_iter_impl_t *impl = (asdf_mapping_iter_impl_t *)*iter_ptr;
    asdf_mapping_t *mapping = impl->mapping;

    if (mapping->value.raw_type != ASDF_VALUE_MAPPING) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            mapping->value.file,
            ASDF_LOG_WARN,
            "%s is not a mapping",
            asdf_value_path(&mapping->value));
#endif
        goto cleanup;
    }

    struct fy_node_pair *pair = NULL;

    if (impl->reverse) {
        pair = fy_node_mapping_reverse_iterate(mapping->value.node, &impl->fy_iter);
    } else {
        pair = fy_node_mapping_iterate(mapping->value.node, &impl->fy_iter);
    }

    if (UNLIKELY(!pair))
        goto cleanup;

    struct fy_node *key_node = fy_node_pair_key(pair);

    if (UNLIKELY(fy_node_get_type(key_node) != FYNT_SCALAR)) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            mapping->value.file,
            ASDF_LOG_WARN,
            "non-scalar key found in mapping %s; non-scalar "
            "keys are not allowed in ASDF; the value will be returned but the key will "
            "be set to NULL",
            asdf_value_path(&mapping->value));
#endif
        impl->pub.key = NULL;
    } else {
        impl->pub.key = fy_node_get_scalar0(key_node);
    }

    struct fy_node *value_node = fy_node_pair_value(pair);
    asdf_value_t *value = asdf_value_create_ex(
        mapping->value.file, value_node, &mapping->value, impl->pub.key, -1);

    if (!value)
        goto cleanup;

    asdf_value_destroy(impl->pub.value);
    impl->pub.value = value;
    return true;

cleanup:
    asdf_mapping_iter_destroy((asdf_mapping_iter_t *)impl);
    *iter_ptr = NULL;
    return false;
}


// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
asdf_value_err_t asdf_mapping_update_ex(
    asdf_mapping_t *mapping, asdf_mapping_t *update, bool prepend) {
    asdf_mapping_iter_t *iter = NULL;

    if (prepend) {
        // Reverse iterate so each item gets prepended in their original order
        iter = asdf_mapping_reverse_iter_init(update);
    } else {
        iter = asdf_mapping_iter_init(update);
    }

    if (!iter)
        return ASDF_VALUE_ERR_OOM;

    asdf_value_err_t err = ASDF_VALUE_OK;

    while (asdf_mapping_iter_next(&iter)) {
        asdf_value_t *copy = asdf_value_copy_deep(iter->value);
        if (!copy) {
            asdf_mapping_iter_destroy(iter);
            return ASDF_VALUE_ERR_OOM;
        }
        err = asdf_mapping_set_ex(mapping, iter->key, copy, prepend);
        if (err) {
            asdf_mapping_iter_destroy(iter);
            break;
        }
    }

    return err;
}


asdf_value_err_t asdf_mapping_update(asdf_mapping_t *mapping, asdf_mapping_t *update) {
    return asdf_mapping_update_ex(mapping, update, false);
}


asdf_value_t *asdf_mapping_pop(asdf_mapping_t *mapping, const char *key) {
    if (UNLIKELY(!mapping || !key))
        return NULL;

    asdf_value_t *value = &mapping->value;
    struct fy_document *tree = asdf_file_tree_document(value->file);

    if (!tree)
        return NULL;

    struct fy_node *key_node = asdf_node_of_string0(tree, key);

    if (UNLIKELY(!key_node)) {
        ASDF_ERROR_OOM(value->file);
        return NULL;
    }

    // fy_node_mapping_remove_by_key() changed its key-ownership contract
    // between libfyaml versions: older ones free the passed lookup key (unless
    // it is the pair's own stored key), newer ones leave it caller-owned (see
    // libfyaml issue #261).  Freeing our own throwaway key is therefore a
    // double free on old libfyaml and a leak if omitted on new.  To stay
    // correct on both, look the pair up first: lookup never takes ownership
    // of the key, so we can (and must) free our throwaway key node here. Then
    // remove using the pair's *own* stored key, which both versions leave to
    // the pair's normal teardown (no double free, no leak), but ugly...
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(value->node, key_node);
    fy_node_free(key_node);

    if (!pair)
        return NULL;

    struct fy_node *node = fy_node_mapping_remove_by_key(value->node, fy_node_pair_key(pair));

    if (!node)
        return NULL;

    return asdf_value_create(value->file, node);
}


/* Sequence functions */
bool asdf_value_is_sequence(asdf_value_t *value) {
    return value->raw_type == ASDF_VALUE_SEQUENCE;
}


int asdf_sequence_size(asdf_sequence_t *sequence) {
    if (UNLIKELY(!sequence) || !asdf_value_is_sequence(&sequence->value)) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            sequence->value.file,
            ASDF_LOG_WARN,
            "%s is not a sequence",
            asdf_value_path(&sequence->value));
#endif
        return -1;
    }

    return fy_node_sequence_item_count(sequence->value.node);
}


asdf_value_t *asdf_sequence_get(asdf_sequence_t *sequence, int index) {
    if (UNLIKELY(!sequence || !asdf_value_is_sequence(&sequence->value))) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            sequence->value.file,
            ASDF_LOG_WARN,
            "%s is not a sequence",
            asdf_value_path(&sequence->value));
#endif
        return NULL;
    }

    struct fy_node *value = fy_node_sequence_get_by_index(sequence->value.node, index);

    if (!value)
        return NULL;

    return asdf_value_create_ex(sequence->value.file, value, &sequence->value, NULL, index);
}


asdf_value_err_t asdf_value_as_sequence(asdf_value_t *value, asdf_sequence_t **out) {
    if (!value)
        return ASDF_VALUE_ERR_UNKNOWN;

    if (value->raw_type != ASDF_VALUE_SEQUENCE)
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    if (LIKELY(out))
        *out = (asdf_sequence_t *)value;

    return ASDF_VALUE_OK;
}


asdf_value_t *asdf_value_of_sequence(asdf_sequence_t *sequence) {
    return sequence ? &sequence->value : NULL;
}


asdf_sequence_t *asdf_sequence_create(asdf_file_t *file) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return NULL;

    struct fy_node *sequence = fy_node_create_sequence(tree);

    if (!sequence) {
        ASDF_ERROR_OOM(file);
        return NULL;
    }

    return (asdf_sequence_t *)asdf_value_create(file, sequence);
}


void asdf_sequence_set_style(asdf_sequence_t *sequence, asdf_yaml_node_style_t style) {
    asdf_value_set_style(&sequence->value, style);
}


void asdf_sequence_destroy(asdf_sequence_t *sequence) {
    if (UNLIKELY(!sequence))
        return;

    asdf_value_destroy(&sequence->value);
}


asdf_sequence_iter_t *asdf_sequence_iter_init_ex(asdf_sequence_t *sequence, bool reverse) {
    asdf_sequence_iter_impl_t *impl = calloc(1, sizeof(asdf_sequence_iter_impl_t));

    if (UNLIKELY(!impl)) {
        ASDF_ERROR_OOM(sequence->value.file);
        return NULL;
    }

    impl->sequence = sequence;
    impl->reverse = reverse;

    if (reverse) {
        impl->pub.index = asdf_sequence_size(sequence);
    } else {
        impl->pub.index = -1;
    }

    return (asdf_sequence_iter_t *)impl;
}


asdf_sequence_iter_t *asdf_sequence_iter_init(asdf_sequence_t *sequence) {
    return asdf_sequence_iter_init_ex(sequence, false);
}


asdf_sequence_iter_t *asdf_sequence_reverse_iter_init(asdf_sequence_t *sequence) {
    return asdf_sequence_iter_init_ex(sequence, true);
}


void asdf_sequence_iter_destroy(asdf_sequence_iter_t *iter) {
    if (!iter)
        return;

    asdf_sequence_iter_impl_t *impl = (asdf_sequence_iter_impl_t *)iter;
    asdf_value_destroy(impl->pub.value);
    free(impl);
}


bool asdf_sequence_iter_next(asdf_sequence_iter_t **iter_ptr) {
    if (!iter_ptr || !*iter_ptr)
        return false;

    asdf_sequence_iter_impl_t *impl = (asdf_sequence_iter_impl_t *)*iter_ptr;
    asdf_sequence_t *sequence = impl->sequence;

    if (UNLIKELY(sequence->value.raw_type != ASDF_VALUE_SEQUENCE)) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            sequence->value.file,
            ASDF_LOG_WARN,
            "%s is not a sequence",
            asdf_value_path(&sequence->value));
#endif
        goto cleanup;
    }

    struct fy_node *value_node = NULL;

    if (impl->reverse) {
        value_node = fy_node_sequence_reverse_iterate(sequence->value.node, &impl->fy_iter);
    } else {
        value_node = fy_node_sequence_iterate(sequence->value.node, &impl->fy_iter);
    }

    if (UNLIKELY(!value_node))
        goto cleanup;

    if (impl->reverse) {
        impl->pub.index--;
    } else {
        impl->pub.index++;
    }

    asdf_value_t *value = asdf_value_create_ex(
        sequence->value.file, value_node, &sequence->value, NULL, impl->pub.index);

    if (!value)
        goto cleanup;

    asdf_value_destroy(impl->pub.value);
    impl->pub.value = value;
    return true;

cleanup:
    asdf_sequence_iter_destroy((asdf_sequence_iter_t *)impl);
    *iter_ptr = NULL;
    return false;
}


/** Sequence append routines
 *
 * May be useful to generalize this a bit further especially if we want to
 * add sequence_insert_* functions too
 */
asdf_value_err_t asdf_sequence_append_string(
    asdf_sequence_t *sequence, const char *str, size_t len) {

    if (!sequence)
        return ASDF_VALUE_ERR_UNKNOWN;

    struct fy_document *tree = asdf_file_tree_document(sequence->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *value_node = asdf_node_of_string(tree, str, len);

    if (fy_node_sequence_append(sequence->value.node, value_node) != 0) {
        ASDF_ERROR_OOM(sequence->value.file);
        return ASDF_VALUE_ERR_OOM;
    }

    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_sequence_append_string0(asdf_sequence_t *sequence, const char *str) {

    if (!sequence)
        return ASDF_VALUE_ERR_UNKNOWN;

    struct fy_document *tree = asdf_file_tree_document(sequence->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *value_node = asdf_node_of_string0(tree, str);

    if (fy_node_sequence_append(sequence->value.node, value_node) != 0) {
        ASDF_ERROR_OOM(sequence->value.file);
        return ASDF_VALUE_ERR_OOM;
    }

    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_sequence_append_null(asdf_sequence_t *sequence) {
    if (!sequence)
        return ASDF_VALUE_ERR_UNKNOWN;

    struct fy_document *tree = asdf_file_tree_document(sequence->value.file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *value_node = asdf_node_of_null(tree);

    if (fy_node_sequence_append(sequence->value.node, value_node) != 0) {
        ASDF_ERROR_OOM(sequence->value.file);
        return ASDF_VALUE_ERR_OOM;
    }

    return ASDF_VALUE_OK;
}


/** Other scalar setters for sequences */
#define ASDF_SEQUENCE_APPEND_TYPE(type) \
    asdf_value_err_t asdf_sequence_append_##type(asdf_sequence_t *sequence, type value) { \
        if (!sequence) \
            return ASDF_VALUE_ERR_UNKNOWN; \
        struct fy_document *tree = asdf_file_tree_document(sequence->value.file); \
        if (!tree) \
            return ASDF_VALUE_ERR_OOM; \
        struct fy_node *value_node = asdf_node_of_##type(tree, value); \
        if (fy_node_sequence_append(sequence->value.node, value_node) != 0) { \
            ASDF_ERROR_OOM(sequence->value.file); \
            return ASDF_VALUE_ERR_OOM; \
        } \
        return ASDF_VALUE_OK; \
    }


#define ASDF_SEQUENCE_APPEND_INT_TYPE(type) \
    asdf_value_err_t asdf_sequence_append_##type(asdf_sequence_t *sequence, type##_t value) { \
        if (!sequence) \
            return ASDF_VALUE_ERR_UNKNOWN; \
        struct fy_document *tree = asdf_file_tree_document(sequence->value.file); \
        if (!tree) \
            return ASDF_VALUE_ERR_OOM; \
        struct fy_node *value_node = asdf_node_of_##type(tree, value); \
        if (fy_node_sequence_append(sequence->value.node, value_node) != 0) { \
            ASDF_ERROR_OOM(sequence->value.file); \
            return ASDF_VALUE_ERR_OOM; \
        } \
        return ASDF_VALUE_OK; \
    }


asdf_value_err_t asdf_sequence_append(asdf_sequence_t *sequence, asdf_value_t *value) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if (!sequence || !value)
        goto cleanup;

    struct fy_document *tree = asdf_file_tree_document(sequence->value.file);

    if (!tree) {
        err = ASDF_VALUE_ERR_OOM;
        goto cleanup;
    }

    struct fy_node *value_node = asdf_value_normalize_node(value);

    if (fy_node_sequence_append(sequence->value.node, value_node) != 0) {
        ASDF_ERROR_OOM(sequence->value.file);
        err = ASDF_VALUE_ERR_OOM;
        goto cleanup;
    }
    err = ASDF_VALUE_OK;
cleanup:
    /* fy_node_sequence_append implicitly frees the original node, so here set it
     * to null to avoid double-freeing it and then just destroy the asdf_value_t */
    value->node = NULL;
    asdf_value_destroy(value);
    return err;
}


#define ASDF_SEQUENCE_APPEND_CONTAINER_TYPE(type) \
    asdf_value_err_t asdf_sequence_append_##type( \
        asdf_sequence_t *sequence, asdf_##type##_t *value) { \
        return asdf_sequence_append(sequence, &value->value); \
    }


ASDF_SEQUENCE_APPEND_TYPE(bool);
ASDF_SEQUENCE_APPEND_INT_TYPE(int8);
ASDF_SEQUENCE_APPEND_INT_TYPE(int16);
ASDF_SEQUENCE_APPEND_INT_TYPE(int32);
ASDF_SEQUENCE_APPEND_INT_TYPE(int64);
ASDF_SEQUENCE_APPEND_INT_TYPE(uint8);
ASDF_SEQUENCE_APPEND_INT_TYPE(uint16);
ASDF_SEQUENCE_APPEND_INT_TYPE(uint32);
ASDF_SEQUENCE_APPEND_INT_TYPE(uint64);
ASDF_SEQUENCE_APPEND_TYPE(float);
ASDF_SEQUENCE_APPEND_TYPE(double);

asdf_value_err_t asdf_sequence_append_timestamp(
    asdf_sequence_t *sequence, const asdf_timestamp_t *value) {
    struct fy_node *node = NULL;
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;

    if (UNLIKELY(!sequence))
        return err;

    err = asdf_node_of_timestamp(asdf_file_tree_document(sequence->value.file), value, &node);

    if (err != ASDF_VALUE_OK)
        return err;

    if (fy_node_sequence_append(sequence->value.node, node) != 0) {
        ASDF_ERROR_OOM(sequence->value.file);
        return ASDF_VALUE_ERR_OOM;
    }

    return ASDF_VALUE_OK;
}

ASDF_SEQUENCE_APPEND_CONTAINER_TYPE(mapping);
ASDF_SEQUENCE_APPEND_CONTAINER_TYPE(sequence);


/** Bulk sequence constructors (asdf_sequence_of_<type>) */

/*
 * Helper: allocate a new sequence and return both the asdf_sequence_t and its
 * backing fy_document.  Returns NULL on failure.
 */
static asdf_sequence_t *sequence_of_begin(asdf_file_t *file, struct fy_document **tree_out) {
    asdf_sequence_t *seq = asdf_sequence_create(file);

    if (!seq)
        return NULL;

    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree) {
        asdf_sequence_destroy(seq);
        return NULL;
    }

    *tree_out = tree;
    return seq;
}


asdf_sequence_t *asdf_sequence_of_null(asdf_file_t *file, int size) {
    struct fy_document *tree = NULL;
    asdf_sequence_t *seq = sequence_of_begin(file, &tree);

    if (!seq)
        return NULL;

    for (int idx = 0; idx < size; idx++) {
        struct fy_node *node = asdf_node_of_null(tree);

        if (!node || fy_node_sequence_append(seq->value.node, node) != 0) {
            ASDF_ERROR_OOM(file);
            asdf_sequence_destroy(seq);
            return NULL;
        }
    }

    return seq;
}


asdf_sequence_t *asdf_sequence_of_string(
    asdf_file_t *file, const char *const *arr, const size_t *lens, int size) {
    struct fy_document *tree = NULL;
    asdf_sequence_t *seq = sequence_of_begin(file, &tree);

    if (!seq)
        return NULL;

    for (int idx = 0; idx < size; idx++) {
        struct fy_node *node = asdf_node_of_string(tree, arr[idx], lens[idx]);

        if (!node || fy_node_sequence_append(seq->value.node, node) != 0) {
            ASDF_ERROR_OOM(file);
            asdf_sequence_destroy(seq);
            return NULL;
        }
    }

    return seq;
}


asdf_sequence_t *asdf_sequence_of_string0(asdf_file_t *file, const char *const *arr, int size) {
    struct fy_document *tree = NULL;
    asdf_sequence_t *seq = sequence_of_begin(file, &tree);

    if (!seq)
        return NULL;

    for (int idx = 0; idx < size; idx++) {
        struct fy_node *node = asdf_node_of_string0(tree, arr[idx]);

        if (!node || fy_node_sequence_append(seq->value.node, node) != 0) {
            ASDF_ERROR_OOM(file);
            asdf_sequence_destroy(seq);
            return NULL;
        }
    }

    return seq;
}


/*
 * Macro to generate asdf_sequence_of_<type> for scalar types whose C type
 * matches the name (bool, float, double).
 */
#define ASDF_SEQUENCE_OF_TYPE(type, ctype) \
    asdf_sequence_t *asdf_sequence_of_##type(asdf_file_t *file, const ctype *arr, int size) { \
        struct fy_document *tree = NULL; \
        asdf_sequence_t *seq = sequence_of_begin(file, &tree); \
        if (!seq) \
            return NULL; \
        for (int idx = 0; idx < size; idx++) { \
            struct fy_node *node = asdf_node_of_##type(tree, arr[idx]); \
            if (!node || fy_node_sequence_append(seq->value.node, node) != 0) { \
                ASDF_ERROR_OOM(file); \
                asdf_sequence_destroy(seq); \
                return NULL; \
            } \
        } \
        return seq; \
    }

/*
 * Variant for integer types whose C type has a _t suffix (int8_t, uint32_t...).
 */
#define ASDF_SEQUENCE_OF_INT_TYPE(type) ASDF_SEQUENCE_OF_TYPE(type, type##_t)


ASDF_SEQUENCE_OF_TYPE(bool, bool)
ASDF_SEQUENCE_OF_INT_TYPE(int8)
ASDF_SEQUENCE_OF_INT_TYPE(int16)
ASDF_SEQUENCE_OF_INT_TYPE(int32)
ASDF_SEQUENCE_OF_INT_TYPE(int64)
ASDF_SEQUENCE_OF_INT_TYPE(uint8)
ASDF_SEQUENCE_OF_INT_TYPE(uint16)
ASDF_SEQUENCE_OF_INT_TYPE(uint32)
ASDF_SEQUENCE_OF_INT_TYPE(uint64)
ASDF_SEQUENCE_OF_TYPE(float, float)
ASDF_SEQUENCE_OF_TYPE(double, double)


asdf_value_t *asdf_sequence_pop(asdf_sequence_t *sequence, int index) {
    if (UNLIKELY(!sequence))
        return NULL;

    asdf_value_t *value = &sequence->value;
    struct fy_node *node = fy_node_sequence_get_by_index(value->node, index);

    if (!node)
        return NULL;

    node = fy_node_sequence_remove(value->node, node);

    if (!node)
        return NULL;

    return asdf_value_create(value->file, node);
}


/** Generic container functions */
asdf_container_iter_t *asdf_container_iter_init_ex(asdf_value_t *container, bool reverse) {
    if (!container)
        return NULL;

    if (container->raw_type != ASDF_VALUE_MAPPING && container->raw_type != ASDF_VALUE_SEQUENCE) {
#ifdef ASDF_LOG_ENABLED
        ASDF_LOG(
            container->file, ASDF_LOG_WARN, "%s is not a container", asdf_value_path(container));
#endif
        return NULL;
    }

    asdf_container_iter_impl_t *impl = calloc(1, sizeof(asdf_container_iter_impl_t));

    if (!impl) {
        ASDF_ERROR_OOM(container->file);
        return NULL;
    }

    impl->container = container;
    impl->is_mapping = (container->raw_type == ASDF_VALUE_MAPPING);

    if (reverse) {
        if (impl->is_mapping) {
            impl->pub.index = asdf_mapping_size((asdf_mapping_t *)container);
        } else {
            impl->pub.index = asdf_sequence_size((asdf_sequence_t *)container);
        }
    } else {
        impl->pub.index = -1;
    }

    if (impl->is_mapping) {
        impl->iter.mapping = asdf_mapping_iter_init_ex((asdf_mapping_t *)container, reverse);
        if (!impl->iter.mapping) {
            free(impl);
            return NULL;
        }
    } else {
        impl->iter.sequence = asdf_sequence_iter_init_ex((asdf_sequence_t *)container, reverse);
        if (!impl->iter.sequence) {
            free(impl);
            return NULL;
        }
    }

    return (asdf_container_iter_t *)impl;
}


asdf_container_iter_t *asdf_container_iter_init(asdf_value_t *container) {
    return asdf_container_iter_init_ex(container, false);
}


asdf_container_iter_t *asdf_container_reverse_iter_init(asdf_value_t *container) {
    return asdf_container_iter_init_ex(container, true);
}


void asdf_container_iter_destroy(asdf_container_iter_t *iter) {
    if (!iter)
        return;

    asdf_container_iter_impl_t *impl = (asdf_container_iter_impl_t *)iter;

    if (impl->is_mapping)
        asdf_mapping_iter_destroy(impl->iter.mapping);
    else
        asdf_sequence_iter_destroy(impl->iter.sequence);

    /* pub.value aliases the sub-iter's value; not independently freed */
    free(impl);
}


bool asdf_container_iter_next(asdf_container_iter_t **iter_ptr) {
    if (!iter_ptr || !*iter_ptr)
        return false;

    asdf_container_iter_impl_t *impl = (asdf_container_iter_impl_t *)*iter_ptr;

    if (impl->is_mapping) {
        if (!asdf_mapping_iter_next(&impl->iter.mapping))
            goto cleanup;

        impl->pub.key = impl->iter.mapping->key;
        impl->pub.value = impl->iter.mapping->value;

        if (((asdf_mapping_iter_impl_t *)impl->iter.mapping)->reverse) {
            impl->pub.index--;
        } else {
            impl->pub.index++;
        }
        return true;
    }

    if (!asdf_sequence_iter_next(&impl->iter.sequence))
        goto cleanup;

    impl->pub.key = NULL;
    impl->pub.index = impl->iter.sequence->index;
    impl->pub.value = impl->iter.sequence->value;
    return true;

cleanup:
    /* sub-iter already freed and nulled by its _next(); just free our wrapper */
    free(impl);
    *iter_ptr = NULL;
    return false;
}


bool asdf_value_is_container(asdf_value_t *value) {
    return value->raw_type == ASDF_VALUE_MAPPING || value->raw_type == ASDF_VALUE_SEQUENCE;
}


int asdf_container_size(asdf_value_t *container) {
    if (UNLIKELY(!container))
        return -1;

    switch (container->raw_type) {
    case ASDF_VALUE_MAPPING:
        return asdf_mapping_size((asdf_mapping_t *)container);
    case ASDF_VALUE_SEQUENCE:
        return asdf_sequence_size((asdf_sequence_t *)container);
    default:
        return -1;
    }
}


/* Extension value functions */

/**
 * Infer whether the value (scalar, mapping, sequence, doesn't matter) is a registered extension
 * type
 */
static asdf_value_err_t asdf_value_infer_extension_type(asdf_value_t *value) {
    if (UNLIKELY(!value))
        return ASDF_VALUE_ERR_UNKNOWN;

    if (value->extension_checked) {
        if (ASDF_VALUE_EXTENSION != value->type)
            return ASDF_VALUE_ERR_TYPE_MISMATCH;

        return ASDF_VALUE_OK;
    }

    value->extension_checked = true;

    const char *tag = asdf_value_tag(value);

    if (!tag)
        // Not a known extension type
        // TODO: Possibly enable the case of implicit extensions based on path
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferring value as extension type for %s", tag);
    const asdf_extension_t *ext = asdf_extension_get(value->file, tag);

    if (!ext)
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    asdf_extension_value_t *ext_value = calloc(1, sizeof(asdf_extension_value_t));

    if (!ext_value) {
        ASDF_ERROR_OOM(value->file);
        return ASDF_VALUE_ERR_OOM;
    }

    ext_value->ext = ext;
    value->type = ASDF_VALUE_EXTENSION;
    // The extension value is treated as a kind of "scalar"
    value->scalar.ext = ext_value;
    return ASDF_VALUE_OK;
}


bool asdf_value_is_extension_type(asdf_value_t *value, const asdf_extension_t *ext) {
    if (ASDF_VALUE_OK != asdf_value_infer_extension_type(value))
        return false;

    return value->scalar.ext && value->scalar.ext->ext == ext;
}


asdf_value_err_t asdf_value_as_extension_type(
    asdf_value_t *value, const asdf_extension_t *ext, void **out) {
    if (!asdf_value_is_extension_type(value, ext))
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    asdf_extension_value_t *extval = value->scalar.ext;

    if (extval->object) {
        if (LIKELY(out))
            *out = (void *)extval->object;

        return ASDF_VALUE_OK;
    }

    assert(ext->vtab && ext->vtab->deserialize);
    // copy the raw value without existing extension inference to pass to the the extension's
    // deserialize method.
    asdf_value_t *raw_value = asdf_value_copy_impl(value, true);

    if (!raw_value) {
        ASDF_ERROR_OOM(value->file);
        return ASDF_VALUE_ERR_OOM;
    }

    asdf_value_err_t err = ext->vtab->deserialize(raw_value, ext->userdata, out);
    asdf_value_destroy(raw_value);

    if (ASDF_VALUE_OK == err)
        extval->object = *out;

    value->err = err;
    return err;
}


asdf_value_t *asdf_value_of_extension_type(
    asdf_file_t *file, const void *obj, const asdf_extension_t *ext) {

    // The first tag registered with an extension is the one written for newly
    // serialized objects
    const char *tag = (ext->tags && ext->tags[0]) ? ext->tags[0] : NULL;

    if (!tag || !ext->vtab || !ext->vtab->serialize) {
        ASDF_ERROR_COMMON(file, ASDF_ERR_EXTENSION_NOT_FOUND, tag ? tag : "(untagged)");
        return NULL;
    }

    asdf_extension_value_t *new_ext = calloc(1, sizeof(asdf_extension_value_t));

    if (!new_ext) {
        ASDF_ERROR_OOM(file);
        return NULL;
    }

    // TODO: This *immediately* serializes the value before its node is even
    // attached anywhere in the tree document.  It would be better to do this
    // lazily (only when attaching) since otherwise can result in a foot-gun
    // especially with ndarrays
    //
    // Should also look into better managing exactly when to attach a new block
    // to the file for an ndarray; look to the Python library for inspiration
    asdf_value_t *value = ext->vtab->serialize(file, obj, ext->userdata);

    // TODO: Might be better if serialize also returned an asdf_value_t so we
    // can report serialization errors better
    if (!value) {
        free(new_ext);
        return NULL;
    }

    // serialize *may* return NULL if an error occurred in the serializer
    // in this case the serializer should the serializer be responsible for setting an error?
    new_ext->object = obj;
    new_ext->ext = ext;
    value->scalar.ext = new_ext;
    value->extension_checked = true;
    value->type = ASDF_VALUE_EXTENSION;
    value->tag = strdup(tag);

    const char *normalized_tag = asdf_file_tag_normalize(file, tag);

    if (!normalized_tag) {
        ASDF_ERROR_OOM(file);
        asdf_value_destroy(value);
        return NULL;
    }

    // Set the tag on the underlying fy_node
    if (fy_node_set_tag(value->node, normalized_tag, FY_NT) != 0) {
        ASDF_ERROR_OOM(file);
        asdf_value_destroy(value);
        return NULL;
    }

    return value;
}


asdf_value_t *asdf_value_of_plain_scalar(asdf_file_t *file, const char *str) {
    if (UNLIKELY(!file || !str))
        return NULL;

    struct fy_document *doc = asdf_file_tree_document(file);

    if (UNLIKELY(!doc))
        return NULL;

    struct fy_node *node = fy_node_create_scalarf(doc, "%s", str);

    if (UNLIKELY(!node))
        return NULL;

    return asdf_value_create(file, node);
}


struct fy_node *asdf_node_of_string(struct fy_document *doc, const char *str, size_t len) {
    if (len > INT_MAX)
        return NULL;

    if (!asdf_yaml_string_is_ambiguous(str, len))
        return fy_node_create_scalarf(doc, "%.*s", (int)len, str);

    /* libfyaml has no API for setting a scalar node's style, so build the
     * node from a single-quoted YAML scalar instead; ambiguous strings never
     * contain line breaks, so the only escaping needed is doubling any ' */
    char *quoted = malloc((len * 2) + 3);

    if (!quoted)
        return NULL;

    char *out = quoted;
    *out++ = '\'';

    for (size_t idx = 0; idx < len; idx++) {
        if (str[idx] == '\'')
            *out++ = '\'';

        *out++ = str[idx];
    }

    *out++ = '\'';
    *out = '\0';
    return fy_node_build_from_malloc_string(doc, quoted, out - quoted);
}


struct fy_node *asdf_node_of_string0(struct fy_document *doc, const char *str) {
    if (!str)
        return NULL;

    return asdf_node_of_string(doc, str, strlen(str));
}


struct fy_node *asdf_node_of_float(struct fy_document *doc, float val) {
    char buf[ASDF_YAML_FLOAT_BUFSIZE];
    asdf_yaml_format_float(buf, sizeof(buf), val, true);
    return fy_node_create_scalarf(doc, "%s", buf);
}


struct fy_node *asdf_node_of_double(struct fy_document *doc, double val) {
    char buf[ASDF_YAML_FLOAT_BUFSIZE];
    asdf_yaml_format_float(buf, sizeof(buf), val, false);
    return fy_node_create_scalarf(doc, "%s", buf);
}


asdf_value_err_t asdf_node_of_timestamp(
    struct fy_document *doc, const asdf_timestamp_t *val, struct fy_node **out) {
    char buf[ASDF_YAML_TIMESTAMP_BUFSIZE];

    if (!doc || !val || !out)
        return ASDF_VALUE_ERR_UNKNOWN;

    if (!asdf_yaml_format_timestamp(buf, sizeof(buf), val))
        return ASDF_VALUE_ERR_EMIT_FAILURE;

    *out = fy_node_create_scalarf(doc, "%s", buf);
    return *out ? ASDF_VALUE_OK : ASDF_VALUE_ERR_OOM;
}


static asdf_value_err_t asdf_value_infer_null(asdf_value_t *value, const char *scalar, size_t len) {
    if (asdf_yaml_scalar_is_null(scalar, len)) {
        value->type = ASDF_VALUE_NULL;
        value->err = ASDF_VALUE_OK;
        return ASDF_VALUE_OK;
    }

    value->type = ASDF_VALUE_UNKNOWN;
    value->err = ASDF_VALUE_ERR_PARSE_FAILURE;
    return ASDF_VALUE_ERR_PARSE_FAILURE;
}


static asdf_value_err_t asdf_value_infer_bool(asdf_value_t *value, const char *scalar, size_t len) {
    bool b_val = false;
    if (asdf_yaml_scalar_is_bool(scalar, len, &b_val)) {
        value->type = ASDF_VALUE_BOOL;
        value->scalar.b = b_val;
        value->err = ASDF_VALUE_OK;
        return ASDF_VALUE_OK;
    }

    value->type = ASDF_VALUE_UNKNOWN;
    value->err = ASDF_VALUE_ERR_PARSE_FAILURE;
    return ASDF_VALUE_ERR_PARSE_FAILURE;
}


static asdf_value_err_t asdf_value_infer_int(asdf_value_t *value, const char *scalar, size_t len) {
    bool negative = false;
    uint64_t magnitude = 0;
    asdf_value_err_t err = asdf_yaml_scalar_is_int(scalar, len, &negative, &magnitude);

    value->type = ASDF_VALUE_UNKNOWN;

    /* Non-negative ints are typed as the smallest unsigned int that fits,
     * negative ints as the smallest signed int */
    if (ASDF_VALUE_OK == err && !negative) {
        if (magnitude <= UINT8_MAX)
            value->type = ASDF_VALUE_UINT8;
        else if (magnitude <= UINT16_MAX)
            value->type = ASDF_VALUE_UINT16;
        else if (magnitude <= UINT32_MAX)
            value->type = ASDF_VALUE_UINT32;
        else
            value->type = ASDF_VALUE_UINT64;

        value->scalar.u = magnitude;
    } else if (ASDF_VALUE_OK == err) {
        if (magnitude > (uint64_t)INT64_MAX + 1) {
            err = ASDF_VALUE_ERR_OVERFLOW;
        } else {
            int64_t i_val = magnitude == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)magnitude;

            if (i_val >= INT8_MIN)
                value->type = ASDF_VALUE_INT8;
            else if (i_val >= INT16_MIN)
                value->type = ASDF_VALUE_INT16;
            else if (i_val >= INT32_MIN)
                value->type = ASDF_VALUE_INT32;
            else
                value->type = ASDF_VALUE_INT64;

            value->scalar.i = i_val;
        }
    }

    value->err = err;
    return err;
}


static asdf_value_err_t asdf_value_infer_float(
    asdf_value_t *value, const char *scalar, size_t len, bool allow_int) {
    double d_val = 0.0;
    asdf_value_err_t err = asdf_yaml_scalar_is_float(scalar, len, allow_int, &d_val);
    if (ASDF_VALUE_OK == err || ASDF_VALUE_ERR_OVERFLOW == err) {
        value->type = ASDF_VALUE_DOUBLE;
        value->scalar.d = d_val;
    } else {
        value->type = ASDF_VALUE_UNKNOWN;
    }
    value->err = err;
    return err;
}


/* The parsed timestamp is not cached in the value (it would grow the scalar
 * union for a rarely used type); asdf_value_as_timestamp re-parses it on
 * each invocation.
 *
 * Could also repurpose the `asdf_extension_value_t` storage mechanism for
 * this but for now take the simpler approach until we see if we really need
 * it.
 */
static asdf_value_err_t asdf_value_infer_timestamp(
    asdf_value_t *value, const char *scalar, size_t len) {
    if (asdf_yaml_scalar_is_timestamp(scalar, len, NULL)) {
        value->type = ASDF_VALUE_TIMESTAMP;
        value->err = ASDF_VALUE_OK;
        return ASDF_VALUE_OK;
    }

    value->type = ASDF_VALUE_UNKNOWN;
    value->err = ASDF_VALUE_ERR_PARSE_FAILURE;
    return ASDF_VALUE_ERR_PARSE_FAILURE;
}


static asdf_value_err_t asdf_value_infer_tagged_scalar_type(
    asdf_value_t *value, const char *scalar, size_t len, const char *tag_str) {
    asdf_yaml_common_tag_t tag = asdf_common_tag_get(tag_str);
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;

#ifdef ASDF_LOG_ENABLED
    if (tag != ASDF_YAML_COMMON_TAG_UNKNOWN) {
        ASDF_LOG(
            value->file,
            ASDF_LOG_TRACE,
            "inferring value type from YAML Common Schema tag: %s",
            tag_str);
    }
#endif

    switch (tag) {
    case ASDF_YAML_COMMON_TAG_UNKNOWN:
        break;
    case ASDF_YAML_COMMON_TAG_NULL:
        err = asdf_value_infer_null(value, scalar, len);
        break;
    case ASDF_YAML_COMMON_TAG_BOOL: {
        err = asdf_value_infer_bool(value, scalar, len);
        break;
    }
    case ASDF_YAML_COMMON_TAG_INT: {
        err = asdf_value_infer_int(value, scalar, len);
        break;
    }
    case ASDF_YAML_COMMON_TAG_FLOAT: {
        err = asdf_value_infer_float(value, scalar, len, true);
        break;
    }
    case ASDF_YAML_COMMON_TAG_STR:
        /* Explicitly tagged as str--just set the value type to str, no need to parse */
        value->type = ASDF_VALUE_STRING;
        err = ASDF_VALUE_OK;
        break;
    case ASDF_YAML_COMMON_TAG_TIMESTAMP:
        err = asdf_value_infer_timestamp(value, scalar, len);
        break;
    }

    return err;
}


static asdf_value_err_t asdf_value_infer_scalar_type(asdf_value_t *value) {
    if (!value)
        return ASDF_VALUE_ERR_UNKNOWN;

    switch (value->type) {
    case ASDF_VALUE_SEQUENCE:
    case ASDF_VALUE_MAPPING:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    default:
        break;
    }

    if (value->type != ASDF_VALUE_SCALAR)
        /* Has already been inferred */
        return ASDF_VALUE_OK;

    if (!((ASDF_VALUE_ERR_UNKNOWN == value->err) || (ASDF_VALUE_OK == value->err)))
        return value->err;

    enum fy_node_style style = fy_node_get_style(value->node);

    /* Quoted / literal styles -> always string */
    switch (style) {
    case FYNS_SINGLE_QUOTED:
    case FYNS_DOUBLE_QUOTED:
    case FYNS_LITERAL:
    case FYNS_FOLDED:
        value->type = ASDF_VALUE_STRING;
        value->err = ASDF_VALUE_OK;
        return ASDF_VALUE_OK;
    default:
        break;
    }

    size_t len = 0;
    const char *scalar = fy_node_get_scalar(value->node, &len);
    const char *tag_str = asdf_value_tag(value);

    /* If Common Schema tag explicitly present, honor it (but verify) */
    if (tag_str) {
        asdf_value_err_t err = asdf_value_infer_tagged_scalar_type(value, scalar, len, tag_str);
        if (ASDF_VALUE_ERR_UNKNOWN != err)
            return err;
    }

    /* Untagged -> core schema heuristics (plain style only) */
    if (ASDF_VALUE_OK == asdf_value_infer_null(value, scalar, len)) {
        ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as null", len, scalar);
        return ASDF_VALUE_OK;
    }

    asdf_value_err_t err = asdf_value_infer_int(value, scalar, len);

    if (ASDF_VALUE_OK == err || ASDF_VALUE_ERR_OVERFLOW == err) {
#ifdef ASDF_LOG_ENABLED
        if (ASDF_VALUE_ERR_OVERFLOW == err)
            ASDF_LOG(
                value->file, ASDF_LOG_TRACE, "inferred %.*s as int (with overflow)", len, scalar);
        else
            ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as int", len, scalar);
#endif
        return err;
    }

    if (ASDF_VALUE_OK == asdf_value_infer_bool(value, scalar, len)) {
        ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as bool", len, scalar);
        return ASDF_VALUE_OK;
    }

    err = asdf_value_infer_float(value, scalar, len, false);

    if (ASDF_VALUE_OK == err || ASDF_VALUE_ERR_OVERFLOW == err) {
#ifdef ASDF_LOG_ENABLED
        if (ASDF_VALUE_ERR_OVERFLOW == err)
            ASDF_LOG(
                value->file, ASDF_LOG_TRACE, "inferred %.*s as float (with overflow)", len, scalar);
        else
            ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as float", len, scalar);
#endif
        return err;
    }

    if (ASDF_VALUE_OK == asdf_value_infer_timestamp(value, scalar, len)) {
        ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as timestamp", len, scalar);
        return ASDF_VALUE_OK;
    }

    /* Otherwise treat as a string */
    ASDF_LOG(value->file, ASDF_LOG_TRACE, "inferred %.*s as string", len, scalar);
    value->type = ASDF_VALUE_STRING;
    value->err = ASDF_VALUE_OK;
    return ASDF_VALUE_OK;
}


asdf_value_type_t asdf_value_get_type(asdf_value_t *value) {
    if (!value)
        return ASDF_VALUE_UNKNOWN;

    if (value->type != ASDF_VALUE_SCALAR)
        return value->type;

    asdf_value_infer_scalar_type(value);
    return value->type;
}


const char *asdf_value_type_string(asdf_value_type_t type) {
    switch (type) {
    default:
    case ASDF_VALUE_UNKNOWN:
        return "<unknown>";
    case ASDF_VALUE_SEQUENCE:
        return "sequence";
    case ASDF_VALUE_MAPPING:
        return "mapping";
    case ASDF_VALUE_SCALAR:
        return "scalar";
    case ASDF_VALUE_STRING:
        return "string";
    case ASDF_VALUE_BOOL:
        return "bool";
    case ASDF_VALUE_NULL:
        return "null";
    case ASDF_VALUE_INT8:
        return "int8";
    case ASDF_VALUE_INT16:
        return "int16";
    case ASDF_VALUE_INT32:
        return "int32";
    case ASDF_VALUE_INT64:
        return "int64";
    case ASDF_VALUE_UINT8:
        return "uint8";
    case ASDF_VALUE_UINT16:
        return "uint16";
    case ASDF_VALUE_UINT32:
        return "uint32";
    case ASDF_VALUE_UINT64:
        return "uint64";
    case ASDF_VALUE_FLOAT:
        return "float";
    case ASDF_VALUE_DOUBLE:
        return "double";
    case ASDF_VALUE_EXTENSION:
        return "<extension>";
    case ASDF_VALUE_TIMESTAMP:
        return "timestamp";
    }
}


/* Helper to define the asdf_value_is_(type) checkers */
#define ASDF_VALUE_IS_SCALAR_TYPE(typ, value_type) \
    bool asdf_value_is_##typ(asdf_value_t *value) { \
        if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK) \
            return false; \
        return value->type == (value_type); \
    }


/* Timestamps can also be read verbatim as strings */
static inline bool asdf_value_type_is_string(asdf_value_type_t type) {
    return type == ASDF_VALUE_STRING || type == ASDF_VALUE_TIMESTAMP;
}


bool asdf_value_is_string(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    return asdf_value_type_is_string(value->type);
}


asdf_value_err_t asdf_value_as_string(asdf_value_t *value, const char **out, size_t *len) {
    asdf_value_err_t err = asdf_value_infer_scalar_type(value);

    if (err != ASDF_VALUE_OK)
        return err;

    if (!asdf_value_type_is_string(value->type))
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    if (LIKELY(out))
        *out = fy_node_get_scalar(value->node, len);

    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_value_as_string0(asdf_value_t *value, const char **out) {
    asdf_value_err_t err = asdf_value_infer_scalar_type(value);

    if (err != ASDF_VALUE_OK)
        return err;

    if (!asdf_value_type_is_string(value->type))
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    if (LIKELY(out))
        *out = fy_node_get_scalar0(value->node);

    return ASDF_VALUE_OK;
}


bool asdf_value_is_scalar(asdf_value_t *value) {
    return (asdf_value_infer_scalar_type(value) == ASDF_VALUE_OK);
}


/**
 * Like `asdf_value_as_string` but returns the unparsed text of a scalar value, ignoring type
 * inference entirely
 */
asdf_value_err_t asdf_value_as_scalar(asdf_value_t *value, const char **out, size_t *len) {
    if (!value)
        return ASDF_VALUE_ERR_UNKNOWN;

    switch (value->type) {
    case ASDF_VALUE_MAPPING:
    case ASDF_VALUE_SEQUENCE:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    default:
        break;
    }

    if (LIKELY(out))
        *out = fy_node_get_scalar(value->node, len);

    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_value_as_scalar0(asdf_value_t *value, const char **out) {
    if (!value)
        return ASDF_VALUE_ERR_UNKNOWN;

    switch (value->type) {
    case ASDF_VALUE_MAPPING:
    case ASDF_VALUE_SEQUENCE:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    default:
        break;
    }

    if (LIKELY(out))
        *out = fy_node_get_scalar0(value->node);

    return ASDF_VALUE_OK;
}


bool asdf_value_is_bool(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_BOOL:
        return true;
    case ASDF_VALUE_UINT8:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return value->scalar.u == 0 || value->scalar.u == 1;
    case ASDF_VALUE_INT8:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT64:
        return value->scalar.i == 0 || value->scalar.i == 1;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_bool(asdf_value_t *value, bool *out) {
    asdf_value_err_t err = asdf_value_infer_scalar_type(value);
    if (err != ASDF_VALUE_OK)
        return err;

    /* Allow casting plain 0/1 (strictly) to bool */
    if (value->type == ASDF_VALUE_UINT8) {
        if (value->scalar.u == 0 || value->scalar.u == 1) {
            *out = value->scalar.b;
            return ASDF_VALUE_OK;
        }
    } else if (value->type != ASDF_VALUE_BOOL) {
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }

    if (LIKELY(out))
        *out = value->scalar.b;

    return ASDF_VALUE_OK;
}


ASDF_VALUE_IS_SCALAR_TYPE(null, ASDF_VALUE_NULL)


bool asdf_value_is_int(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_INT8:
    case ASDF_VALUE_UINT8:
        return true;
    default:
        return false;
    }
}


bool asdf_value_is_int8(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_INT8:
        return true;
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT64:
        return value->scalar.i >= INT8_MIN && value->scalar.u <= INT8_MAX;
    case ASDF_VALUE_UINT8:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= INT8_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_int8(asdf_value_t *value, int8_t *out) {
    asdf_value_err_t err = asdf_value_infer_scalar_type(value);

    if (err != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (int8_t)value->scalar.i;

        if (value->scalar.i > INT8_MAX || value->scalar.i < INT8_MIN)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (int8_t)value->scalar.u;

        // Return anyways but indicate an overflow
        if (value->scalar.u > INT8_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_int16(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
    case ASDF_VALUE_UINT8:
        return true;
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT64:
        return value->scalar.i >= INT16_MIN && value->scalar.u <= INT16_MAX;
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= INT16_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_int16(asdf_value_t *value, int16_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        if (LIKELY(out))
            *out = (int16_t)value->scalar.i;

        if (value->scalar.i > INT16_MAX || value->scalar.i < INT16_MIN)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (int16_t)value->scalar.u;

        if (value->scalar.u > INT16_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_int32(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
    case ASDF_VALUE_UINT8:
    case ASDF_VALUE_UINT16:
        return true;
    case ASDF_VALUE_INT64:
        return value->scalar.i >= INT32_MIN && value->scalar.u <= INT32_MAX;
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= INT32_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_int32(asdf_value_t *value, int32_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        if (LIKELY(out))
            *out = (int32_t)value->scalar.i;

        if (value->scalar.i > INT32_MAX || value->scalar.i < INT32_MIN)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (int32_t)value->scalar.u;

        if (value->scalar.u > INT32_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_int64(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        return true;
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= INT64_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_int64(asdf_value_t *value, int64_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        if (LIKELY(out))
            *out = value->scalar.i;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (int64_t)value->scalar.u;

        if (value->scalar.u > INT64_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_uint8(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_UINT8:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return true;
    case ASDF_VALUE_INT8:
        return value->scalar.i >= 0;
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT64:
        return value->scalar.i >= 0 && value->scalar.i <= UINT8_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_uint8(asdf_value_t *value, uint8_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = value->scalar.u;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (int64_t)value->scalar.u;

        if (value->scalar.u > UINT8_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT8:
        // Allow if it doesn't underflow, otherwise still return the value but
        // indicate underflow (but we use OVERFLOW here; doesn't distinguish)
        if (LIKELY(out))
            *out = value->scalar.i;

        if (value->scalar.i < 0)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = value->scalar.i;

        if (value->scalar.i < 0 || value->scalar.i > UINT8_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_uint16(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        return true;
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= UINT16_MAX;
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        return value->scalar.i >= 0;
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT64:
        return value->scalar.i >= 0 && value->scalar.i <= UINT16_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_uint16(asdf_value_t *value, uint16_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (uint16_t)value->scalar.u;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (uint16_t)value->scalar.u;

        if (value->scalar.u > UINT16_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        // Allow if it doesn't underflow, otherwise still return the value but
        // indicate underflow (but we use OVERFLOW here; doesn't distinguish)
        if (LIKELY(out))
            *out = (uint16_t)value->scalar.i;

        if (value->scalar.i < 0)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (uint16_t)value->scalar.i;

        if (value->scalar.i < 0 || value->scalar.i > UINT16_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_uint32(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        return true;
    case ASDF_VALUE_UINT64:
        return value->scalar.u <= UINT32_MAX;
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        return value->scalar.i >= 0;
    case ASDF_VALUE_INT64:
        return value->scalar.i >= 0 && value->scalar.i <= UINT16_MAX;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_uint32(asdf_value_t *value, uint32_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (uint32_t)value->scalar.u;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        // Allow if it doesn't underflow, otherwise still return the value but
        // indicate underflow (but we use OVERFLOW here; doesn't distinguish)
        if (LIKELY(out))
            *out = (uint32_t)value->scalar.i;

        if (value->scalar.i < 0)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_INT64:
        // Return anyways but indicate an overflow
        if (LIKELY(out))
            *out = (uint32_t)value->scalar.u;

        if (value->scalar.u > UINT32_MAX)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_uint64(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        return true;
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        return value->scalar.i >= 0;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_uint64(asdf_value_t *value, uint64_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = value->scalar.u;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        // Allow if it doesn't underflow, otherwise still return the value but
        // indicate underflow (but we use OVERFLOW here; doesn't distinguish)
        if (LIKELY(out))
            *out = (uint64_t)value->scalar.i;

        if (value->scalar.i < 0)
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


bool asdf_value_is_float(asdf_value_t *value) {
    if (asdf_value_infer_scalar_type(value) != ASDF_VALUE_OK)
        return false;

    switch (value->type) {
    case ASDF_VALUE_DOUBLE:
    case ASDF_VALUE_FLOAT:
        return true;
    default:
        return false;
    }
}


asdf_value_err_t asdf_value_as_float(asdf_value_t *value, float *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_FLOAT:
        if (LIKELY(out))
            *out = (float)value->scalar.d;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_DOUBLE: {
        float flt = (float)value->scalar.d;
        if (LIKELY(out))
            *out = flt;

        /* Only an overflow if a finite double became non-finite (not .inf/.nan) */
        if (!isfinite(flt) && isfinite(value->scalar.d))
            return ASDF_VALUE_ERR_OVERFLOW;

        return ASDF_VALUE_OK;
    }
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


ASDF_VALUE_IS_SCALAR_TYPE(double, ASDF_VALUE_DOUBLE)


asdf_value_err_t asdf_value_as_double(asdf_value_t *value, double *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    switch (value->type) {
    case ASDF_VALUE_DOUBLE:
    case ASDF_VALUE_FLOAT:
        if (LIKELY(out))
            *out = value->scalar.d;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT64:
    case ASDF_VALUE_INT32:
    case ASDF_VALUE_INT16:
    case ASDF_VALUE_INT8:
        if (LIKELY(out))
            *out = (double)value->scalar.i;
        return ASDF_VALUE_OK;
    case ASDF_VALUE_UINT64:
    case ASDF_VALUE_UINT32:
    case ASDF_VALUE_UINT16:
    case ASDF_VALUE_UINT8:
        if (LIKELY(out))
            *out = (double)value->scalar.u;
        return ASDF_VALUE_OK;
    default:
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }
}


ASDF_VALUE_IS_SCALAR_TYPE(timestamp, ASDF_VALUE_TIMESTAMP)


asdf_value_err_t asdf_value_as_timestamp(asdf_value_t *value, asdf_timestamp_t *out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_UNKNOWN;
    const char *scalar = NULL;
    size_t len = 0;

    if ((err = asdf_value_infer_scalar_type(value)) != ASDF_VALUE_OK)
        return err;

    if (value->type != ASDF_VALUE_TIMESTAMP)
        return ASDF_VALUE_ERR_TYPE_MISMATCH;

    if (UNLIKELY(!out))
        return ASDF_VALUE_OK;

    scalar = fy_node_get_scalar(value->node, &len);

    if (!asdf_yaml_scalar_is_timestamp(scalar, len, out))
        return ASDF_VALUE_ERR_PARSE_FAILURE;

    return ASDF_VALUE_OK;
}


bool asdf_value_is_type(asdf_value_t *value, asdf_value_type_t type) {
    switch (type) {
    case ASDF_VALUE_UNKNOWN:
        return false;
    case ASDF_VALUE_SEQUENCE:
        return asdf_value_is_sequence(value);
    case ASDF_VALUE_MAPPING:
        return asdf_value_is_mapping(value);
    case ASDF_VALUE_SCALAR:
        return asdf_value_is_scalar(value);
    case ASDF_VALUE_STRING:
        return asdf_value_is_string(value);
    case ASDF_VALUE_BOOL:
        return asdf_value_is_bool(value);
    case ASDF_VALUE_NULL:
        return asdf_value_is_null(value);
    case ASDF_VALUE_INT8:
        return asdf_value_is_int8(value);
    case ASDF_VALUE_INT16:
        return asdf_value_is_int16(value);
    case ASDF_VALUE_INT32:
        return asdf_value_is_int32(value);
    case ASDF_VALUE_INT64:
        return asdf_value_is_int64(value);
    case ASDF_VALUE_UINT8:
        return asdf_value_is_uint8(value);
    case ASDF_VALUE_UINT16:
        return asdf_value_is_uint16(value);
    case ASDF_VALUE_UINT32:
        return asdf_value_is_uint32(value);
    case ASDF_VALUE_UINT64:
        return asdf_value_is_uint64(value);
    case ASDF_VALUE_FLOAT:
        return asdf_value_is_float(value);
    case ASDF_VALUE_DOUBLE:
        return asdf_value_is_double(value);
    case ASDF_VALUE_EXTENSION:
        return (ASDF_VALUE_OK == asdf_value_infer_extension_type(value));
    case ASDF_VALUE_TIMESTAMP:
        return asdf_value_is_timestamp(value);
    }
    return false;
}


asdf_value_err_t asdf_value_as_type(asdf_value_t *value, asdf_value_type_t type, void *out) {
    switch (type) {
    case ASDF_VALUE_UNKNOWN:
        if (LIKELY(out))
            (*(asdf_value_t **)out) = asdf_value_copy(value);

        return ASDF_VALUE_OK;
    case ASDF_VALUE_SEQUENCE:
        if (!asdf_value_is_sequence(value))
            return ASDF_VALUE_ERR_TYPE_MISMATCH;

        if (LIKELY(out))
            (*(asdf_value_t **)out) = asdf_value_copy(value);

        return ASDF_VALUE_OK;
    case ASDF_VALUE_MAPPING:
        if (!asdf_value_is_mapping(value))
            return ASDF_VALUE_ERR_TYPE_MISMATCH;

        if (LIKELY(out))
            (*(asdf_value_t **)out) = asdf_value_copy(value);

        return ASDF_VALUE_OK;
    case ASDF_VALUE_SCALAR:
        return asdf_value_as_scalar0(value, (const char **)out);
    case ASDF_VALUE_STRING:
        return asdf_value_as_string0(value, (const char **)out);
    case ASDF_VALUE_BOOL:
        return asdf_value_as_bool(value, (bool *)out);
    case ASDF_VALUE_NULL:
        if (!asdf_value_is_null(value))
            return ASDF_VALUE_ERR_TYPE_MISMATCH;

        return ASDF_VALUE_OK;
    case ASDF_VALUE_INT8:
        return asdf_value_as_int8(value, (int8_t *)out);
    case ASDF_VALUE_INT16:
        return asdf_value_as_int16(value, (int16_t *)out);
    case ASDF_VALUE_INT32:
        return asdf_value_as_int32(value, (int32_t *)out);
    case ASDF_VALUE_INT64:
        return asdf_value_as_int64(value, (int64_t *)out);
    case ASDF_VALUE_UINT8:
        return asdf_value_as_uint8(value, (uint8_t *)out);
    case ASDF_VALUE_UINT16:
        return asdf_value_as_uint16(value, (uint16_t *)out);
    case ASDF_VALUE_UINT32:
        return asdf_value_as_uint32(value, (uint32_t *)out);
    case ASDF_VALUE_UINT64:
        return asdf_value_as_uint64(value, (uint64_t *)out);
    case ASDF_VALUE_FLOAT:
        return asdf_value_as_float(value, (float *)out);
    case ASDF_VALUE_DOUBLE:
        return asdf_value_as_double(value, (double *)out);
    case ASDF_VALUE_EXTENSION:
        // Not supported through this function so we return ERR_TYPE_MISMATCH
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    case ASDF_VALUE_TIMESTAMP:
        return asdf_value_as_timestamp(value, (asdf_timestamp_t *)out);
    }
    return ASDF_VALUE_ERR_TYPE_MISMATCH;
}


/** Typed value creation functions */
asdf_value_t *asdf_value_of_string(asdf_file_t *file, const char *value, size_t len) {
    if (UNLIKELY(!file))
        return NULL;

    struct fy_document *doc = asdf_file_tree_document(file);
    struct fy_node *node = asdf_node_of_string(doc, value, len);

    if (UNLIKELY((!node)))
        return NULL;

    asdf_value_t *val = asdf_value_create(file, node);

    if (LIKELY(val)) {
        val->type = ASDF_VALUE_STRING;
        val->raw_type = ASDF_VALUE_STRING;
    }

    return val;
}


asdf_value_t *asdf_value_of_string0(asdf_file_t *file, const char *value) {
    if (UNLIKELY(!file))
        return NULL;

    struct fy_document *doc = asdf_file_tree_document(file);
    struct fy_node *node = asdf_node_of_string0(doc, value);

    if (UNLIKELY((!node)))
        return NULL;

    asdf_value_t *val = asdf_value_create(file, node);

    if (LIKELY(val)) {
        val->type = ASDF_VALUE_STRING;
        val->raw_type = ASDF_VALUE_STRING;
    }

    return val;
}


asdf_value_t *asdf_value_of_null(asdf_file_t *file) {
    if (UNLIKELY(!file))
        return NULL;

    struct fy_document *doc = asdf_file_tree_document(file);
    struct fy_node *node = asdf_node_of_null(doc);

    if (UNLIKELY((!node)))
        return NULL;

    asdf_value_t *val = asdf_value_create(file, node);

    if (LIKELY(val)) {
        val->type = ASDF_VALUE_NULL;
        val->raw_type = ASDF_VALUE_NULL;
    }

    return val;
}


#define ASDF_VALUE_OF_TYPE(typename, typ, value_type, scalar_field, scalar_field_typ) \
    asdf_value_t *asdf_value_of_##typename(asdf_file_t * file, typ value) { \
        if (UNLIKELY(!file)) \
            return NULL; \
        struct fy_document *doc = asdf_file_tree_document(file); \
        struct fy_node *node = asdf_node_of_##typename(doc, value); \
        if (UNLIKELY((!node))) \
            return NULL; \
        asdf_value_t *val = asdf_value_create(file, node); \
        if (LIKELY(val)) { \
            val->type = value_type; \
            val->raw_type = value_type; \
            val->scalar.scalar_field = (scalar_field_typ)value; \
        } \
        return val; \
    }


ASDF_VALUE_OF_TYPE(bool, bool, ASDF_VALUE_BOOL, b, bool);
ASDF_VALUE_OF_TYPE(int8, int8_t, ASDF_VALUE_INT8, i, int64_t);
ASDF_VALUE_OF_TYPE(int16, int16_t, ASDF_VALUE_INT16, i, int64_t);
ASDF_VALUE_OF_TYPE(int32, int32_t, ASDF_VALUE_INT32, i, int64_t);
ASDF_VALUE_OF_TYPE(int64, int64_t, ASDF_VALUE_INT64, i, int64_t);
ASDF_VALUE_OF_TYPE(uint8, uint8_t, ASDF_VALUE_UINT8, u, uint64_t);
ASDF_VALUE_OF_TYPE(uint16, uint16_t, ASDF_VALUE_UINT16, u, uint64_t);
ASDF_VALUE_OF_TYPE(uint32, uint32_t, ASDF_VALUE_UINT32, u, uint64_t);
ASDF_VALUE_OF_TYPE(uint64, uint64_t, ASDF_VALUE_UINT64, u, uint64_t);
ASDF_VALUE_OF_TYPE(float, float, ASDF_VALUE_FLOAT, d, double);
ASDF_VALUE_OF_TYPE(double, double, ASDF_VALUE_DOUBLE, d, double);


asdf_value_t *asdf_value_of_timestamp(asdf_file_t *file, const asdf_timestamp_t *value) {
    if (UNLIKELY(!file || !value))
        return NULL;

    struct fy_document *doc = asdf_file_tree_document(file);
    struct fy_node *node = NULL;

    if (asdf_node_of_timestamp(doc, value, &node) != ASDF_VALUE_OK)
        return NULL;

    asdf_value_t *val = asdf_value_create(file, node);

    if (LIKELY(val)) {
        val->type = ASDF_VALUE_TIMESTAMP;
        val->raw_type = ASDF_VALUE_TIMESTAMP;
    }

    return val;
}


#define ASDF_VALUE_FIND_ITER_MIN_CAPACITY 8
#define ASDF_VALUE_FIND_ITER_MAX_DEPTH 256

static inline asdf_find_frame_t *asdf_find_iter_push_frame(
    asdf_find_iter_impl_t *iter, asdf_value_t *container, asdf_depth_t depth);

static asdf_find_iter_impl_t *asdf_find_iter_create(
    asdf_value_t *root,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth) {
    asdf_find_iter_impl_t *impl = calloc(1, sizeof(asdf_find_iter_impl_t));

    if (!impl)
        return NULL;

    impl->pred = pred;
    impl->depth_first = depth_first;
    impl->descend_pred = descend_pred;
    impl->max_depth = max_depth;
    // Initial small frame stack; use max_depth as a heuristic when available
    impl->frame_cap = (max_depth < 0) ? ASDF_VALUE_FIND_ITER_MIN_CAPACITY
                                      : (((max_depth > ASDF_VALUE_FIND_ITER_MAX_DEPTH)
                                              ? ASDF_VALUE_FIND_ITER_MAX_DEPTH
                                              : max_depth + 1));
    impl->frames = calloc(impl->frame_cap, sizeof(asdf_find_frame_t));

    if (!impl->frames) {
        free(impl);
        return NULL;
    }

    asdf_find_iter_push_frame(impl, root, 0);
    return impl;
}


/** Doubles the frame capacity when needed */
static inline asdf_find_frame_t *asdf_find_iter_push_frame(
    asdf_find_iter_impl_t *iter, asdf_value_t *container, asdf_depth_t depth) {
    // Refuse to push a new frame if we are already at max-depth or the new
    // container doesn't match the descend predicate.
    // Always allow push though if frame_count == 0; that is, the root node is
    // always searched through regardless of descend_pred.
    if ((iter->max_depth >= 0 && depth > iter->max_depth) ||
        (iter->frame_count > 0 && iter->descend_pred && !iter->descend_pred(container)))
        return NULL;

    if (iter->frame_count == iter->frame_cap) {
        size_t new_frame_cap = iter->frame_cap * 2;
        asdf_find_frame_t *new_frames = realloc(
            iter->frames, new_frame_cap * sizeof(asdf_find_frame_t));

        if (!new_frames) {
            ASDF_ERROR_OOM(container->file);
            return NULL;
        }

        iter->frames = new_frames;
        iter->frame_cap = new_frame_cap;
    }

    asdf_find_frame_t *frame = &iter->frames[iter->frame_count++];
    ZERO_MEMORY(frame, sizeof(asdf_find_frame_t));
    frame->container = container;
    frame->iter = asdf_container_iter_init(container);
    frame->is_mapping = container->raw_type == ASDF_VALUE_MAPPING;
    frame->depth = depth;
    return frame;
}


/**
 * Pop the idx-th frame from the stack
 *
 * Breadth-first traversal can be slightly more expensive here since we have
 * to shift all the frames down.
 */
static inline void asdf_find_iter_pop_frame(asdf_find_iter_impl_t *iter, size_t idx) {
    asdf_find_frame_t *frame = &iter->frames[idx];

    asdf_container_iter_destroy(frame->iter);

    if (frame->owns_container)
        asdf_value_destroy(frame->container);

    ZERO_MEMORY(frame, sizeof(asdf_find_frame_t));

    if (idx != iter->frame_count - 1) {
        // Normally we only pop from the bottom in BFS (idx == 0), but let's
        // handle generic idx
        memmove(
            &iter->frames[idx],
            &iter->frames[idx + 1],
            (iter->frame_count - idx - 1) * sizeof(asdf_find_frame_t));
    }

    iter->frame_count--;
}


/** DFS strategy for the find iterator */
static asdf_value_t *asdf_find_iter_next_dfs(asdf_find_iter_impl_t *iter) {
    assert(iter->frame_count > 0);
    asdf_find_frame_t *frame = &iter->frames[iter->frame_count - 1];

    if (!frame->visited) {
        frame->visited = true;
        return frame->container;
    }

    while (asdf_container_iter_next(&frame->iter)) {
        asdf_value_t *child = frame->iter->value;
        if (asdf_value_is_container(child)) {
            asdf_find_iter_push_frame(iter, child, frame->depth + 1);
            return NULL;
        }

        return child;
    }
    asdf_find_iter_pop_frame(iter, iter->frame_count - 1);
    return NULL;
}


/** BFS strategy for the find iterator */
static asdf_value_t *asdf_find_iter_next_bfs(asdf_find_iter_impl_t *iter) {
    assert(iter->frame_count > 0);
    asdf_find_frame_t *frame = &iter->frames[0];

    if (!frame->visited) {
        frame->visited = true;
        return frame->container;
    }

    while (asdf_container_iter_next(&frame->iter)) {
        asdf_value_t *child = frame->iter->value;
        if (asdf_value_is_container(child)) {
            // In BFS, copy the child before pushing: the next container_iter_next
            // call will destroy the original value wrapper.
            asdf_find_frame_t *new_frame = asdf_find_iter_push_frame(
                iter, asdf_value_copy(child), frame->depth + 1);

            if (!new_frame)
                return NULL;

            new_frame->visited = true;
            new_frame->owns_container = true;
        }

        return child;
    }
    asdf_find_iter_pop_frame(iter, 0);
    return NULL;
}


/**
 * The core of the find iterator
 *
 * We maintain our own little stack of values being descended into (similar
 * to the implementation of `asdf_info`) so that we can traverse the tree
 * to arbitrary (modulo system resource) depths without blowing the C stack.
 */
static asdf_value_t *asdf_find_iter_step(asdf_find_iter_impl_t *iter) {
    if (!iter->frame_count)
        return NULL;

    // Originally had this all combined together, but I think the logic is
    // clearer if we split the DFS and BFS versions into separate subroutines
    // even though there's a lot of overlap.
    if (iter->depth_first)
        return asdf_find_iter_next_dfs(iter);

    return asdf_find_iter_next_bfs(iter);
}


asdf_find_iter_t *asdf_find_iter_init_ex(
    asdf_value_t *root,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth) {
    if (!asdf_value_is_container(root))
        return NULL;

    return (asdf_find_iter_t *)asdf_find_iter_create(
        root, pred, depth_first, descend_pred, max_depth);
}


asdf_find_iter_t *asdf_find_iter_init(asdf_value_t *root, asdf_value_pred_t pred) {
    return asdf_find_iter_init_ex(root, pred, false, NULL, -1);
}


void asdf_find_iter_destroy(asdf_find_iter_t *iter) {
    if (!iter)
        return;

    asdf_find_iter_impl_t *impl = (asdf_find_iter_impl_t *)iter;

    while (impl->frame_count > 0)
        asdf_find_iter_pop_frame(impl, impl->frame_count - 1);

    free(impl->frames);
    free(impl);
}


bool asdf_value_find_iter_next(asdf_find_iter_t **iter_ptr) {
    if (!iter_ptr || !*iter_ptr)
        return false;

    asdf_find_iter_impl_t *impl = (asdf_find_iter_impl_t *)*iter_ptr;
    impl->pub.value = NULL;

    asdf_value_t *current = NULL;

    while (impl->frame_count > 0) {
        current = asdf_find_iter_step(impl);
        if (current && (!impl->pred || impl->pred(current))) {
            impl->pub.value = current;
            return true;
        }
    }

    asdf_find_iter_destroy((asdf_find_iter_t *)impl);
    *iter_ptr = NULL;
    return false;
}


asdf_value_t *asdf_value_find_ex(
    asdf_value_t *root,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth) {
    if (!asdf_value_is_container(root)) {
        if (!pred || pred(root))
            return asdf_value_copy(root);
        return NULL;
    }

    asdf_find_iter_t *iter = asdf_find_iter_init_ex(
        root, pred, depth_first, descend_pred, max_depth);
    if (!iter)
        return NULL;

    if (!asdf_value_find_iter_next(&iter))
        return NULL;

    asdf_value_t *result = asdf_value_copy(iter->value);
    asdf_find_iter_destroy(iter);
    return result;
}


asdf_value_t *asdf_value_find(asdf_value_t *root, asdf_value_pred_t pred) {
    return asdf_value_find_ex(root, pred, false, NULL, -1);
}


/** Value insertions */


static inline struct fy_node *asdf_node_sequence_get_by_index(
    struct fy_node *sequence, ssize_t index) {
    // libfyaml only supports ``int`` for sequence indices so to be on the safe
    // side return NULL if the index is too large
    if (index > INT_MAX)
        return NULL;

    return fy_node_sequence_get_by_index(sequence, (int)index);
}


static bool asdf_node_is_null(struct fy_node *node) {
    if (!node)
        return false;

    if (fy_node_get_type(node) != FYNT_SCALAR)
        return false;

    size_t len = 0;
    fy_node_get_scalar(node, &len);
    return len == 0;
}


/** Utilities for asdf_node_insert_at */
static bool asdf_node_sequence_materialize(
    struct fy_document *doc, struct fy_node *sequence, ssize_t size) {
    int cur_size = fy_node_sequence_item_count(sequence);

    if (cur_size >= size)
        return true;

    for (int idx = 0; idx < (size - cur_size); idx++) {
        struct fy_node *null = fy_node_create_scalar(doc, "null", FY_NT);

        if (!null)
            return false;

        if (fy_node_sequence_append(sequence, null) != 0)
            return false;
    }

    return true;
}


static struct fy_node *asdf_node_create_single_path_component(
    struct fy_document *doc,
    struct fy_node *root,
    const asdf_yaml_path_component_t *comp,
    struct fy_node *parent,
    const asdf_yaml_path_component_t *sibling,
    struct fy_node *final) {

    struct fy_node *node = NULL;

    switch (comp->target) {
    case ASDF_YAML_PC_TARGET_ANY:
        // Ambiguous case--if the parent node exists and is a sequence,
        // treat as a sequence insertion; if it exists and is a mapping
        // treat as a mapping insertion, otherwise create a new sequence
        if (fy_node_is_mapping(parent)) {
            node = fy_node_mapping_lookup_by_string(parent, comp->key, FY_NT);
        } else if (fy_node_is_sequence(parent)) {
            node = asdf_node_sequence_get_by_index(parent, comp->index);
        }
        break;
    case ASDF_YAML_PC_TARGET_MAP:
        if (fy_node_is_mapping(parent))
            node = fy_node_mapping_lookup_by_string(parent, comp->key, FY_NT);
        else {
            return NULL;
        }
        break;
    case ASDF_YAML_PC_TARGET_SEQ:
        if (fy_node_is_sequence(parent))
            node = asdf_node_sequence_get_by_index(parent, comp->index);
        else {
            return NULL;
        }
        break;
    }

    if (!node) {
        if (!sibling) {
            // The final node to insert in the path
            node = final;
        } else {
            switch (sibling->target) {
            case ASDF_YAML_PC_TARGET_ANY:
                if (parent == root)
                    node = fy_node_create_mapping(doc);
                else
                    node = fy_node_create_sequence(doc);
                break;
            case ASDF_YAML_PC_TARGET_MAP:
                node = fy_node_create_mapping(doc);
                break;
            case ASDF_YAML_PC_TARGET_SEQ:
                node = fy_node_create_sequence(doc);
                break;
            }
        }
    }

    return node;
}

static asdf_value_err_t asdf_node_materialize_path(
    struct fy_document *doc,
    struct fy_node *root,
    struct fy_node *node,
    const asdf_yaml_path_t *path) {
    struct fy_node *parent = root;
    struct fy_node *current = NULL;
    isize n_components = asdf_yaml_path_size(path);
    const asdf_yaml_path_component_t *comp = asdf_yaml_path_at(path, 0);
    const asdf_yaml_path_component_t *next = comp;

    if (!next)
        return ASDF_VALUE_ERR_NOT_FOUND;

    for (isize idx = 0; idx < n_components; idx++) {
        assert(parent);
        comp = next;

        if (idx == n_components - 1) {
            next = NULL;
        } else {
            next = asdf_yaml_path_at(path, idx + 1);
            assert(next);
        }

        current = asdf_node_create_single_path_component(doc, root, comp, parent, next, node);

        if (!current)
            return ASDF_VALUE_ERR_NOT_FOUND;

        if (fy_node_is_mapping(parent)) {
            struct fy_node *key = asdf_node_of_string0(doc, comp->key);

            if (!key)
                return ASDF_VALUE_ERR_OOM;

            if (fy_node_mapping_append(parent, key, current) != 0)
                return ASDF_VALUE_ERR_OOM;

        } else if (fy_node_is_sequence(parent)) {
            if (!asdf_node_sequence_materialize(doc, parent, comp->index))
                return ASDF_VALUE_ERR_OOM;

            if (fy_node_sequence_append(parent, current) != 0)
                return ASDF_VALUE_ERR_OOM;
        }

        parent = current;
    }

    return ASDF_VALUE_OK;
}


static asdf_value_err_t asdf_doc_set_root_from_path(
    struct fy_document *doc,
    struct fy_node *node,
    struct fy_node **root_out,
    asdf_yaml_path_t *path) {
    assert(doc && node && root_out && path);
    const asdf_yaml_path_component_t *comp = asdf_yaml_path_at(path, 0);
    struct fy_node *root = *root_out;

    if (!comp)
        return ASDF_VALUE_ERR_NOT_FOUND;

    // Special case--if the first path element is of type MAP and its key is
    // the empty string, the node is *replacing* the entire document root
    if (comp->target == ASDF_YAML_PC_TARGET_MAP && strlen(comp->key) == 0) {
        if (!fy_document_set_root(doc, node))
            return ASDF_VALUE_ERR_NOT_FOUND;

        *root_out = node;
        return ASDF_VALUE_OK;
    }

    // If no root, create it!  The root will *always* default to a mapping
    // unless the path absolutely insists it not be.
    if (!root || asdf_node_is_null(root)) {
        if (comp->target == ASDF_YAML_PC_TARGET_SEQ)
            root = fy_node_create_sequence(doc);
        else
            root = fy_node_create_mapping(doc);

        if (fy_document_set_root(doc, root) != 0)
            return ASDF_VALUE_ERR_OOM;

        *root_out = root;
    }

    if (!root)
        return ASDF_VALUE_ERR_OOM;

    return ASDF_VALUE_OK;
}

/**
 * Insert a `struct fy_node` into the document at the given (root-anchored) path
 *
 * If there is already a node at the given path that's the easy path--it is
 * just replaced with the new node.  Otherwise, if ``materalize=false`` we
 * return `ASDF_VALUE_ERR_NOT_FOUND`.
 *
 * But if ``materialize=true`` the full path structure is materialized into
 * the document including all intermediate mappings and sequences represented
 * on the path.
 */
asdf_value_err_t asdf_node_insert_at(
    struct fy_document *doc, const char *path, struct fy_node *node, bool materialize) {

    // Happy path--node already exists at the path
    // NOTE: Don't use fy_document_insert_at for this because it frees the
    // node after calling, even if unsuccessful!  It's very weird
    struct fy_node *root = fy_document_root(doc);
    struct fy_node *target = fy_node_by_path(root, path, FY_NT, FYNWF_PTR_YAML);

    if (!target || fy_node_insert(target, node) != 0) {
        if (!materialize)
            return ASDF_VALUE_ERR_NOT_FOUND;
    } else {
        fy_node_free(node);
        return ASDF_VALUE_OK;
    }

    asdf_value_err_t err = ASDF_VALUE_OK;

    // Parse the full path and try to materialize it
    asdf_yaml_path_t yaml_path = asdf_yaml_path_init();

    if (!(asdf_yaml_path_parse(path, &yaml_path))) {
        // We return this also in the case of a simply invalid path
        err = ASDF_VALUE_ERR_NOT_FOUND;
        goto cleanup;
    }

    if (asdf_yaml_path_size(&yaml_path) < 1) {
        // Strange case--shouldn't happen
        err = ASDF_VALUE_ERR_NOT_FOUND;
        goto cleanup;
    }

    err = asdf_doc_set_root_from_path(doc, node, &root, &yaml_path);

    if (err != ASDF_VALUE_OK)
        goto cleanup;


    err = asdf_node_materialize_path(doc, root, node, &yaml_path);
cleanup:
    asdf_yaml_path_drop(&yaml_path);
    return err;
}


/** Timestamp helpers */

#define MONTHS_PER_YEAR 12
#define TM_YEAR_BASE 1900
/* 1970-01-01 was a Thursday */
#define EPOCH_WEEKDAY 4
#define DAYS_PER_WEEK 7


static bool asdf_utc_offset_valid(int32_t utc_offset) {
    return utc_offset > -ASDF_SECONDS_PER_DAY && utc_offset < ASDF_SECONDS_PER_DAY &&
           utc_offset % ASDF_SECONDS_PER_MINUTE == 0;
}


int asdf_timestamp_from_tm(
    asdf_timestamp_t *out, const struct tm *wall, int32_t nanoseconds, int32_t utc_offset) {
    int64_t year = 0;
    int64_t month = 0;

    if (UNLIKELY(
            !out || !wall || nanoseconds < 0 || nanoseconds >= ASDF_NANOSECONDS_PER_SECOND ||
            !asdf_utc_offset_valid(utc_offset)))
        return -1;

    /* Normalize the month into the year, then let the remaining fields carry
     * over naturally, as mktime does */
    year = (int64_t)wall->tm_year + TM_YEAR_BASE + asdf_floor_div(wall->tm_mon, MONTHS_PER_YEAR);
    month = asdf_floor_mod(wall->tm_mon, MONTHS_PER_YEAR) + 1;
    out->seconds = asdf_time_seconds_from_civil(
                       year, (int)month, wall->tm_mday, wall->tm_hour, wall->tm_min, wall->tm_sec) -
                   utc_offset;
    out->nanoseconds = nanoseconds;
    out->utc_offset = utc_offset;
    out->flags = 0;
    return 0;
}


int asdf_timestamp_to_tm(const asdf_timestamp_t *timestamp, struct tm *out, bool local) {
    int64_t seconds = 0;
    int64_t days = 0;
    int64_t seconds_of_day = 0;
    int64_t year = 0;
    int month = 0;
    int day = 0;

    if (UNLIKELY(!timestamp || !out || !asdf_utc_offset_valid(timestamp->utc_offset)))
        return -1;

    seconds = timestamp->seconds;

    if (local) {
        if ((timestamp->utc_offset > 0 && seconds > INT64_MAX - timestamp->utc_offset) ||
            (timestamp->utc_offset < 0 && seconds < INT64_MIN - timestamp->utc_offset))
            return -1;

        seconds += timestamp->utc_offset;
    }

    days = asdf_floor_div(seconds, ASDF_SECONDS_PER_DAY);
    seconds_of_day = asdf_floor_mod(seconds, ASDF_SECONDS_PER_DAY);
    asdf_time_civil_from_days(days, &year, &month, &day);

    if (year - TM_YEAR_BASE > INT_MAX || year - TM_YEAR_BASE < INT_MIN)
        return -1;

    memset(out, 0, sizeof(*out));
    out->tm_year = (int)(year - TM_YEAR_BASE);
    out->tm_mon = month - 1;
    out->tm_mday = day;
    out->tm_hour = (int)(seconds_of_day / ASDF_SECONDS_PER_HOUR);
    out->tm_min = (int)((seconds_of_day % ASDF_SECONDS_PER_HOUR) / ASDF_SECONDS_PER_MINUTE);
    out->tm_sec = (int)(seconds_of_day % ASDF_SECONDS_PER_MINUTE);
    out->tm_wday = (int)asdf_floor_mod(days + EPOCH_WEEKDAY, DAYS_PER_WEEK);
    out->tm_yday = (int)(days - asdf_time_days_from_civil(year, 1, 1));
    out->tm_isdst = 0;
    return 0;
}


int asdf_timestamp_from_timespec(asdf_timestamp_t *out, const struct timespec *spec) {
    if (!out || !spec || spec->tv_nsec < 0 || spec->tv_nsec >= ASDF_NANOSECONDS_PER_SECOND)
        return -1;

    out->seconds = (int64_t)spec->tv_sec;
    out->nanoseconds = (int32_t)spec->tv_nsec;
    out->utc_offset = 0;
    out->flags = 0;
    return 0;
}


int asdf_timestamp_to_timespec(const asdf_timestamp_t *timestamp, struct timespec *out) {
    if (!timestamp || !out || timestamp->nanoseconds < 0 ||
        timestamp->nanoseconds >= ASDF_NANOSECONDS_PER_SECOND)
        return -1;

    /* time_t may be 32 bits */
    if ((int64_t)(time_t)timestamp->seconds != timestamp->seconds)
        return -1;

    out->tv_sec = (time_t)timestamp->seconds;
    out->tv_nsec = timestamp->nanoseconds;
    return 0;
}


int asdf_timestamp_now(asdf_timestamp_t *out) {
    struct timespec spec = {0};

#ifdef TIME_UTC
    if (timespec_get(&spec, TIME_UTC) != TIME_UTC)
        return -1;
#else
    if (clock_gettime(CLOCK_REALTIME, &spec) != 0)
        return -1;
#endif

    return asdf_timestamp_from_timespec(out, &spec);
}
