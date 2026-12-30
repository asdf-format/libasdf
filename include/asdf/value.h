/**
 * Structures and methods pertaining to ASDF tree values
 */

//

#ifndef ASDF_VALUE_H
#define ASDF_VALUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include <asdf/util.h>
#include <asdf/yaml.h>

ASDF_BEGIN_DECLS


/**
 * .. _value-types:
 *
 * Types
 * -----
 */


/**
 * Opaque struct representing a generic value from the ASDF tree
 */
typedef struct asdf_value asdf_value_t;

/**
 * Tags used to identify the type of a value in the ASDF tree
 *
 * See e.g. `asdf_value_get_type` to get the known type of an `asdf_value_t`.
 */
typedef enum {
    /** Unknown type; typically not encountered except in a parsing error */
    ASDF_VALUE_UNKNOWN,

    /** A YAML sequence (array) */
    ASDF_VALUE_SEQUENCE,

    /** A YAML mapping (a.k.a. dict, hash, etc.) */
    ASDF_VALUE_MAPPING,

    /** A generic scalar before coerced to a more specific type */
    ASDF_VALUE_SCALAR,

    /**
     * A string
     *
     * A scalar is considered a string if it is explicitly quoted with single-
     * or double-quotes, or uses a literal or folded scalar representation style
     * in the YAML document, or any other scalar that cannot be coerced to one
     * of the other types defined in the `YAML Core Schema`_.
     */
    ASDF_VALUE_STRING,

    /**
     * A bool
     *
     * Values have this type if they are unquoted scalars ``true/True/TRUE`` or
     * ``false/False/FALSE`` (case-sensitive).
     */
    ASDF_VALUE_BOOL,

    /**
     * A null value
     *
     * Values are null if a key in a mapping is followed by nothing but
     * whitespace (there is no explicit value given) or if it contains the
     * unquoted scalars ``null/Null/NULL/~`` (case-sensitive).
     */
    ASDF_VALUE_NULL,

    /** Signed 8-bit integer */
    ASDF_VALUE_INT8,

    /** Signed 16-bit integer */
    ASDF_VALUE_INT16,

    /** Signed 32-bit integer */
    ASDF_VALUE_INT32,

    /** Signed 64-bit integer */
    ASDF_VALUE_INT64,

    /** Unsigned 8-bit integer */
    ASDF_VALUE_UINT8,

    /** Unsigned 16-bit integer */
    ASDF_VALUE_UINT16,

    /** Unsigned 32-bit integer */
    ASDF_VALUE_UINT32,

    /** Unsigned 64-bit integer */
    ASDF_VALUE_UINT64,

    /** 32-bit IEEE float */
    ASDF_VALUE_FLOAT,

    /** 64-bit IEEE float */
    ASDF_VALUE_DOUBLE,

    /**
     * Extension type
     *
     * Recognized if the value has a tag associated with a registered
     * extension.
     */
    ASDF_VALUE_EXTENSION,

    /**
     * A YAML timestamp (``tag:yaml.org,2002:timestamp``)
     *
     * Values have this type if they are explicitly tagged ``!!timestamp``, or
     * are unquoted scalars in one of the forms given by the `YAML timestamp`_
     * type, e.g. ``2001-12-14``, ``2001-12-14T21:59:43.10Z``, or
     * ``2001-12-14 21:59:43.10 -5``.  See `asdf_timestamp_t`.
     *
     * Timestamps can also be read as strings with ``asdf_value_as_string``,
     * which returns their text as written without conversion.
     *
     * .. _YAML timestamp: https://yaml.org/type/timestamp.html
     */
    ASDF_VALUE_TIMESTAMP
} asdf_value_type_t;


/**
 * Return type for many functions that return a value out of the ASDF tree
 *
 * `ASDF_VALUE_OK` means that the path to the value exists, and that the value
 * could be read as the type corresponding to the getter (e.g.
 * `asdf_get_string` returns an existing string).  Other values of this enum
 * are all errors, the most common being `ASDF_VALUE_ERR_NOT_FOUND` or
 * `ASDF_VALUE_ERR_TYPE_MISMATCH`.
 */
typedef enum {
    /** An unknown or unspecified error occurred */
    ASDF_VALUE_ERR_UNKNOWN = -2,

    /**
     * Error when the given :ref:`yaml-pointer` does not correspond to a path
     * in the ASDF tree
     */
    ASDF_VALUE_ERR_NOT_FOUND = -1,

    /** The value was read successfully */
    ASDF_VALUE_OK = 0,

    /**
     * A typed getter like `asdf_get_string` was called on a path that does
     * not point to a string (but some other type)
     */
    ASDF_VALUE_ERR_TYPE_MISMATCH,

    /**
     * This error mostly occurs if a value had an explicit tag like ``!!int``
     * but could not be parsed as an int.
     */
    ASDF_VALUE_ERR_PARSE_FAILURE,

    /**
     * Error that can be returned when attempting to serialize values that are
     * not in a valid state (e.g. user-defined extension values)
     */
    ASDF_VALUE_ERR_EMIT_FAILURE,

    /**
     * Error that occurs mostly in the ``asdf_get_(u)int<N>`` such as
     * `asdf_get_int8` or `asdf_get_float` or `asdf_get_double` functions if
     * the value looks like a numeric value but cannot be represented in the C
     * type returned by the function.
     */
    ASDF_VALUE_ERR_OVERFLOW,

    /**
     * Error returned when memory could not be allocated for the returned
     * object (typically only if the system is out of memory).
     */
    ASDF_VALUE_ERR_OOM,

    /**
     * Error returned when setting a value on a file or other value set to
     * read-only/immutable.
     */
    ASDF_VALUE_ERR_READ_ONLY
} asdf_value_err_t;


// Forward-declaration
typedef struct asdf_file asdf_file_t;


/**
 * .. _value-generic:
 *
 * Generic values
 * --------------
 */


/**
 * Free memory held by an `asdf_value_t`
 *
 * Calling this does *not* destroy any memory allocated for C-native data
 * coerced from the value, including extension types.  It just frees up the
 * `asdf_value_t` that wrapped it.
 *
 * :param value: The `asdf_value_t *` handle
 */
ASDF_EXPORT void asdf_value_destroy(asdf_value_t *value);


/**
 * Copy an `asdf_value_t`
 *
 * This performs a deep-copy of a value and may be used in certain cases
 * (such as container iteration) when the user needs an owned copy of the
 * value.
 *
 * The new copied value is not initially attached to the YAML tree, so
 * modification to its underlying value is not reflected in the YAML; it
 * may be inserted elsewhere in the tree later.
 *
 * :param value: The `asdf_value_t *` to copy
 * :return: A new deep-copied `asdf_value_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_value_t *asdf_value_copy(asdf_value_t *value);

/**
 * Get the specific `asdf_value_type_t` of a generic `asdf_value_t`
 *
 * :param value: The `asdf_value_t *` handle
 * :return: The `asdf_value_type_t` enum member representing the value type
 */
ASDF_EXPORT asdf_value_type_t asdf_value_get_type(asdf_value_t *value);


/**
 * Get full :ref:`yaml-pointer` path of an `asdf_value_t`
 *
 * If the value was created manually and not yet attached to a file, this
 * will return ``NULL``.
 *
 * :param value: The `asdf_value_t *` handle
 * :return: The path as a string (this is owned by the `asdf_value_t *` and
 *   must not be freed) or ``NULL`` if the value does not yet have a path in
 *   the document.
 */
ASDF_EXPORT const char *asdf_value_path(asdf_value_t *value);

/**
 * Get the parent value, if any, of the given value
 *
 * :param value: The `asdf_value_t *` handle
 * :return: An `asdf_value_t *` of its parent mapping or sequence; if the input
 *   value is the root node, or is not an attached value, the parent is NULL
 */
ASDF_EXPORT asdf_value_t *asdf_value_parent(asdf_value_t *value);

/**
 * Returns a human-readable string representation of an `asdf_value_type_t`;
 * useful for error-reporting
 */
ASDF_EXPORT const char *asdf_value_type_string(asdf_value_type_t type);

/**
 * Return the value's tag if it has an *explicit* tag (implicit tags are not
 * returned)
 */
ASDF_EXPORT const char *asdf_value_tag(asdf_value_t *value);

// Forward-declaration needed for `asdf_value_file`
typedef struct asdf_file asdf_file_t;

/** Get the `asdf_file_t *` handle to the file to which a value belongs */
ASDF_EXPORT asdf_file_t *asdf_value_file(asdf_value_t *value);

/**
 * .. _value-mappings:
 *
 * Mappings
 * --------
 */

/**
 * Opaque struct represening a mapping value
 *
 * .. note::
 *
 *   By design, it is safe to cast a an `asdf_value_t *` to
 *   `asdf_mapping_t *` so long as the value has been checked to be a
 *   mapping.
 */
typedef struct asdf_mapping asdf_mapping_t;

/** Return ``true`` if ``value`` holds a YAML mapping */
ASDF_EXPORT bool asdf_value_is_mapping(asdf_value_t *value);

/**
 * Return the number of key/value entries in ``mapping``
 *
 * :param mapping: The `asdf_mapping_t *` to query
 * :return: The number of entries currently in the mapping
 */
ASDF_EXPORT int asdf_mapping_size(asdf_mapping_t *mapping);

/**
 * Obtain a typed `asdf_mapping_t *` view of a generic value
 *
 * On success writes the `asdf_mapping_t *` into ``*out`` and returns
 * ``ASDF_VALUE_OK``.  Returns an error code and leaves ``*out`` unchanged if
 * ``value`` is not a mapping.
 *
 * :param value: The generic `asdf_value_t *` to inspect
 * :param out: Receives the `asdf_mapping_t *` on success
 * :return: ``ASDF_VALUE_OK`` on success, otherwise an `asdf_value_err_t` error
 */
ASDF_EXPORT asdf_value_err_t asdf_value_as_mapping(asdf_value_t *value, asdf_mapping_t **out);

/**
 * Return the generic `asdf_value_t *` view of a mapping
 *
 * The returned pointer shares ownership with ``mapping``; the caller must not
 * free it independently.
 *
 * :param mapping: The `asdf_mapping_t *` to wrap
 * :return: The same object as a generic `asdf_value_t *`
 */
ASDF_EXPORT asdf_value_t *asdf_value_of_mapping(asdf_mapping_t *mapping);

/**
 * Create a new, empty mapping attached to ``file``
 *
 * The caller owns the returned mapping and must eventually release it with
 * `asdf_mapping_destroy`, or transfer ownership by inserting it into a parent
 * mapping or sequence.  Returns ``NULL`` on allocation failure.
 *
 * :param file: The `asdf_file_t *` that will own the mapping
 * :return: A new `asdf_mapping_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_mapping_t *asdf_mapping_create(asdf_file_t *file);

/**
 * Set the YAML node style used when serializing ``mapping``
 *
 * :param mapping: The `asdf_mapping_t *` to modify
 * :param style: The desired `asdf_yaml_node_style_t` (e.g. block or flow)
 */
ASDF_EXPORT void asdf_mapping_set_style(asdf_mapping_t *mapping, asdf_yaml_node_style_t style);

/**
 * Deep-copy a mapping
 *
 * The returned mapping is not attached to the tree; it may be inserted
 * elsewhere later or released with `asdf_mapping_destroy`.
 *
 * :param mapping: The `asdf_mapping_t *` to copy
 * :return: A new `asdf_mapping_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_mapping_t *asdf_mapping_copy(asdf_mapping_t *mapping);

/**
 * Free a mapping and all values it contains
 *
 * Must not be called on a mapping that has been inserted into a parent mapping
 * or sequence -- ownership transfers at that point.
 *
 * :param mapping: The `asdf_mapping_t *` to free
 */
ASDF_EXPORT void asdf_mapping_destroy(asdf_mapping_t *mapping);

/**
 * Return an `asdf_value_t` from the given mapping at a given key
 *
 * If the key does not exist in the mapping, or the first argument is not a
 * mapping at all, returns `NULL`
 *
 * :param mapping: An `asdf_mapping_t *` containing a mapping
 * :param key: The key into the mapping
 * :return: The `asdf_value_t *` wrapping the value at that key, if any.
 *   Make sure to release it with `asdf_value_destroy` when no-longer needed.
 */
ASDF_EXPORT asdf_value_t *asdf_mapping_get(asdf_mapping_t *mapping, const char *key);

/**
 * Iterator handle for traversing a mapping value
 *
 * Initialize with `asdf_mapping_iter_init`.  After each successful call to
 * `asdf_mapping_iter_next`, the ``key`` and ``value`` fields hold the current
 * mapping entry and are valid until the next call to `asdf_mapping_iter_next`
 * or `asdf_mapping_iter_destroy`.  If the value must outlive the current
 * iteration step, copy it with `asdf_value_copy`.
 *
 * .. warning::
 *
 *   Modifying the mapping while iterating over it results in undefined
 *   behavior.
 */
typedef struct {
    /** Current key */
    const char *key;
    /** Current value */
    asdf_value_t *value;
} asdf_mapping_iter_t;

/**
 * Create a new iterator over ``mapping``
 *
 * :param mapping: The `asdf_mapping_t *` to iterate over
 * :return: A new `asdf_mapping_iter_t *` handle, or ``NULL`` on allocation failure
 */
ASDF_EXPORT asdf_mapping_iter_t *asdf_mapping_iter_init(asdf_mapping_t *mapping);

/**
 * Create a new reverse iterator over ``mapping``
 *
 * :param mapping: The `asdf_mapping_t *` to iterate over
 * :return: A new `asdf_mapping_iter_t *` handle, or ``NULL`` on allocation failure
 */
ASDF_EXPORT asdf_mapping_iter_t *asdf_mapping_reverse_iter_init(asdf_mapping_t *mapping);

/**
 * Advance the iterator to the next mapping entry
 *
 * On success, `asdf_mapping_iter_t.key` and `asdf_mapping_iter_t.value` are
 * updated to the current entry.  When iteration is exhausted the iterator is
 * freed automatically and ``*iter`` is set to ``NULL``.
 *
 * Typical usage::
 *
 *   asdf_mapping_iter_t *iter = asdf_mapping_iter_init(mapping);
 *   while (asdf_mapping_iter_next(&iter)) {
 *       // iter->key and iter->value are valid here
 *   }
 *
 * For early exit call `asdf_mapping_iter_destroy` before breaking::
 *
 *   asdf_mapping_iter_t *iter = asdf_mapping_iter_init(mapping);
 *   while (asdf_mapping_iter_next(&iter)) {
 *       if (done) {
 *           asdf_mapping_iter_destroy(iter);
 *           break;
 *       }
 *   }
 *
 * :param iter: Pointer to the iterator handle; set to ``NULL`` on exhaustion
 * :return: ``true`` if an entry was found; ``false`` when iteration is done
 */
ASDF_EXPORT bool asdf_mapping_iter_next(asdf_mapping_iter_t **iter);

/**
 * Release resources held by an in-progress mapping iterator
 *
 * Call this only when breaking out of iteration early.  Safe to call with
 * ``NULL``.
 *
 * :param iter: The `asdf_mapping_iter_t *` to destroy
 */
ASDF_EXPORT void asdf_mapping_iter_destroy(asdf_mapping_iter_t *iter);


/**
 * Update / merge a mapping with key/value pairs from a second mapping
 *
 * If keys in the RHS mapping already exist in the LHS they are overwritten,
 * otherwise appended.
 *
 * Values in the RHS mapping are *copied* during the update process, so the
 * RHS mapping remains valid.
 *
 * :param mapping: The `asdf_mapping_t *` to update in place (the LHS)
 * :param update: The `asdf_mapping_t *` whose entries are merged in (the RHS);
 *   it is left unmodified
 * :return: ``ASDF_VALUE_OK`` on success, otherwise an `asdf_value_err_t` error
 */
ASDF_EXPORT asdf_value_err_t asdf_mapping_update(asdf_mapping_t *mapping, asdf_mapping_t *update);


/**
 * Remove a value from a mapping and return the removed value
 *
 * :param mapping: The `asdf_mapping_t *` handle
 * :param key: The of the item to remove
 * :return: The generic `asdf_value_t *` of the removed value if any, or NULL if the key did not
 *     exist or on errors
 */
ASDF_EXPORT asdf_value_t *asdf_mapping_pop(asdf_mapping_t *mapping, const char *key);

/**
 * Set values on a mapping
 *
 * ``asdf_mapping_set`` inserts an existing generic `asdf_value_t *`; ownership
 * of ``value`` transfers to the mapping on success.
 *
 * The ``asdf_mapping_set_<type>`` variants construct a new value from a C
 * scalar and insert it in one step.  ``asdf_mapping_set_string`` takes an
 * explicit byte length; ``asdf_mapping_set_string0`` expects a NUL-terminated
 * string.  ``asdf_mapping_set_null`` takes no value argument.  All other
 * scalar variants accept the corresponding C type directly.
 *
 * ``asdf_mapping_set_mapping`` and ``asdf_mapping_set_sequence`` insert a
 * nested container, transferring ownership of the supplied container to the
 * parent mapping on success.
 *
 * In every case, if ``key`` already exists in the mapping its previous value
 * is replaced.  All functions return ``ASDF_VALUE_OK`` on success or an
 * `asdf_value_err_t` error code on failure.
 */

/**
 * Set a generic `asdf_value_t *` on a mapping at the given key
 *
 * If the key already exists in the mapping its value will be overwritten
 *
 * :param mapping: Handle to the `asdf_mapping_t` to update
 * :param key: The key at which to insert the value
 * :param value: Generic `asdf_value_t *` to insert into the mapping
 * :return: `ASDF_VALUE_OK` on success or another `asdf_value_err_t`
 */
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set(asdf_mapping_t *mapping, const char *key, asdf_value_t *value);

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_string(asdf_mapping_t *mapping, const char *key, const char *str, size_t len);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_string0(asdf_mapping_t *mapping, const char *key, const char *str);

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_bool(asdf_mapping_t *mapping, const char *key, bool val);

ASDF_EXPORT asdf_value_err_t asdf_mapping_set_null(asdf_mapping_t *mapping, const char *key);

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_int8(asdf_mapping_t *mapping, const char *key, int8_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_int16(asdf_mapping_t *mapping, const char *key, int16_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_int32(asdf_mapping_t *mapping, const char *key, int32_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_int64(asdf_mapping_t *mapping, const char *key, int64_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_uint8(asdf_mapping_t *mapping, const char *key, uint8_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_uint16(asdf_mapping_t *mapping, const char *key, uint16_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_uint32(asdf_mapping_t *mapping, const char *key, uint32_t val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_uint64(asdf_mapping_t *mapping, const char *key, uint64_t val);

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_float(asdf_mapping_t *mapping, const char *key, float val);
ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_double(asdf_mapping_t *mapping, const char *key, double val);

// Forward-declaration
typedef struct asdf_timestamp_t asdf_timestamp_t;

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_timestamp(asdf_mapping_t *mapping, const char *key, const asdf_timestamp_t *val);

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_mapping(asdf_mapping_t *mapping, const char *key, asdf_mapping_t *value);

// Forward-declaration
typedef struct asdf_sequence asdf_sequence_t;

ASDF_EXPORT asdf_value_err_t
asdf_mapping_set_sequence(asdf_mapping_t *mapping, const char *key, asdf_sequence_t *value);


/**
 * .. _value-sequences:
 *
 * Sequences
 * ---------
 */

/**
 * Opaque struct representing a sequence value
 *
 * .. note::
 *
 *   By design, it is safe to cast a an `asdf_value_t *` to
 *   `asdf_sequence_t *` so long as the value has been checked to be a
 *   sequence.
 */
typedef struct asdf_sequence asdf_sequence_t;

/** Return true if ``value`` holds a YAML sequence */
ASDF_EXPORT bool asdf_value_is_sequence(asdf_value_t *value);

/**
 * Return the number of items in ``sequence``
 *
 * :param sequence: The `asdf_sequence_t *` to query
 * :return: The number of items currently in the sequence
 */
ASDF_EXPORT int asdf_sequence_size(asdf_sequence_t *sequence);

/**
 * Return the value at ``index`` in ``sequence``
 *
 * Negative indices are supported (e.g. ``-1`` for the last item).  Returns
 * ``NULL`` if ``index`` is out of range.
 *
 * :param sequence: The `asdf_sequence_t *` to query
 * :param index: Zero-based index; negative indices count from the end
 * :return: The `asdf_value_t *` at that position, or ``NULL``
 */
ASDF_EXPORT asdf_value_t *asdf_sequence_get(asdf_sequence_t *sequence, int index);

/**
 * Obtain a typed `asdf_sequence_t *` view of a generic value
 *
 * On success writes the `asdf_sequence_t *` into ``*out`` and returns
 * ``ASDF_VALUE_OK``.  Returns an error code and leaves ``*out`` unchanged if
 * ``value`` is not a sequence.
 *
 * :param value: The generic `asdf_value_t *` to inspect
 * :param out: Receives the `asdf_sequence_t *` on success
 * :return: ``ASDF_VALUE_OK`` on success, otherwise an `asdf_value_err_t` error
 */
ASDF_EXPORT asdf_value_err_t asdf_value_as_sequence(asdf_value_t *value, asdf_sequence_t **out);

/**
 * Return the generic `asdf_value_t *` view of a sequence
 *
 * The returned pointer shares ownership with ``sequence``; the caller must
 * not free it independently.
 *
 * :param sequence: The `asdf_sequence_t *` to wrap
 * :return: The same object as a generic `asdf_value_t *`
 */
ASDF_EXPORT asdf_value_t *asdf_value_of_sequence(asdf_sequence_t *sequence);

/**
 * Create a new, empty sequence attached to ``file``
 *
 * The caller owns the returned sequence and must eventually release it with
 * `asdf_sequence_destroy`, or transfer ownership by inserting it into a
 * mapping or parent sequence.  Returns ``NULL`` on allocation failure.
 *
 * :param file: The `asdf_file_t *` that will own the sequence
 * :return: A new `asdf_sequence_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_sequence_t *asdf_sequence_create(asdf_file_t *file);

/**
 * Set the YAML node style used when serializing ``sequence``
 *
 * :param sequence: The `asdf_sequence_t *` to modify
 * :param style: The desired `asdf_yaml_node_style_t` (e.g. block or flow)
 */
ASDF_EXPORT void asdf_sequence_set_style(asdf_sequence_t *sequence, asdf_yaml_node_style_t style);

/**
 * Free a sequence and all values it contains
 *
 * Must not be called on a sequence that has been inserted into a mapping or
 * parent sequence -- ownership transfers at that point.
 *
 * :param sequence: The `asdf_sequence_t *` to free
 */
ASDF_EXPORT void asdf_sequence_destroy(asdf_sequence_t *sequence);


/**
 * Iterator handle for traversing a sequence value
 *
 * Initialize with `asdf_sequence_iter_init`.  After each successful call to
 * `asdf_sequence_iter_next`, the ``index`` and ``value`` fields hold the
 * current element and are valid until the next call to
 * `asdf_sequence_iter_next` or `asdf_sequence_iter_destroy`.
 *
 * .. warning::
 *
 *   Modifying the sequence while iterating over it results in undefined
 *   behavior.
 */
typedef struct {
    /** Current value */
    asdf_value_t *value;
    /** Index of the current value */
    int index;
} asdf_sequence_iter_t;

/**
 * Create a new iterator over ``sequence``
 *
 * :param sequence: The `asdf_sequence_t *` to iterate over
 * :return: A new `asdf_sequence_iter_t *` handle, or ``NULL`` on allocation failure
 */
ASDF_EXPORT asdf_sequence_iter_t *asdf_sequence_iter_init(asdf_sequence_t *sequence);

/**
 * Create a new reverse iterator over ``sequence``
 *
 * :param sequence: The `asdf_sequence_t *` to iterate over
 * :return: A new `asdf_sequence_iter_t *` handle, or ``NULL`` on allocation failure
 */
ASDF_EXPORT asdf_sequence_iter_t *asdf_sequence_reverse_iter_init(asdf_sequence_t *sequence);

/**
 * Advance the iterator to the next sequence element
 *
 * Typical usage::
 *
 *   asdf_sequence_iter_t *iter = asdf_sequence_iter_init(sequence);
 *   while (asdf_sequence_iter_next(&iter)) {
 *       // iter->index and iter->value are valid here
 *   }
 *
 * :param iter: Pointer to the iterator handle; set to ``NULL`` on exhaustion
 * :return: ``true`` if an element was found; ``false`` when iteration is done
 */
ASDF_EXPORT bool asdf_sequence_iter_next(asdf_sequence_iter_t **iter);

/**
 * Release resources held by an in-progress sequence iterator
 *
 * Call this only when breaking out of iteration early.  Safe to call with
 * ``NULL``.
 *
 * :param iter: The `asdf_sequence_iter_t *` to destroy
 */
ASDF_EXPORT void asdf_sequence_iter_destroy(asdf_sequence_iter_t *iter);


/**
 * Append a value to a sequence
 *
 * ``asdf_sequence_append`` appends an existing generic `asdf_value_t *`.
 * Ownership of ``value`` transfers to ``sequence`` on success.
 *
 * The ``asdf_sequence_append_<type>`` variants construct a new value from a C
 * scalar and append it in one step.  ``asdf_sequence_append_string`` takes an
 * explicit byte length; ``asdf_sequence_append_string0`` expects a
 * NUL-terminated string.  ``asdf_sequence_append_null`` takes no value
 * argument.  All other variants accept the corresponding C type directly.
 *
 * ``asdf_sequence_append_mapping`` and ``asdf_sequence_append_sequence``
 * transfer ownership of the supplied container to the parent sequence on
 * success.
 *
 * All functions return ``ASDF_VALUE_OK`` on success or an `asdf_value_err_t`
 * error code on failure.
 */
ASDF_EXPORT asdf_value_err_t asdf_sequence_append(asdf_sequence_t *sequence, asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t
asdf_sequence_append_string(asdf_sequence_t *sequence, const char *str, size_t len);
ASDF_EXPORT asdf_value_err_t
asdf_sequence_append_string0(asdf_sequence_t *sequence, const char *str);

ASDF_EXPORT asdf_value_err_t asdf_sequence_append_bool(asdf_sequence_t *sequence, bool val);

ASDF_EXPORT asdf_value_err_t asdf_sequence_append_null(asdf_sequence_t *sequence);

ASDF_EXPORT asdf_value_err_t asdf_sequence_append_int8(asdf_sequence_t *sequence, int8_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_int16(asdf_sequence_t *sequence, int16_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_int32(asdf_sequence_t *sequence, int32_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_int64(asdf_sequence_t *sequence, int64_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_uint8(asdf_sequence_t *sequence, uint8_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_uint16(asdf_sequence_t *sequence, uint16_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_uint32(asdf_sequence_t *sequence, uint32_t val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_uint64(asdf_sequence_t *sequence, uint64_t val);

ASDF_EXPORT asdf_value_err_t asdf_sequence_append_float(asdf_sequence_t *sequence, float val);
ASDF_EXPORT asdf_value_err_t asdf_sequence_append_double(asdf_sequence_t *sequence, double val);

ASDF_EXPORT asdf_value_err_t
asdf_sequence_append_timestamp(asdf_sequence_t *sequence, const asdf_timestamp_t *val);

ASDF_EXPORT asdf_value_err_t
asdf_sequence_append_mapping(asdf_sequence_t *sequence, asdf_mapping_t *value);
ASDF_EXPORT asdf_value_err_t
asdf_sequence_append_sequence(asdf_sequence_t *sequence, asdf_sequence_t *value);


/**
 * Create a new sequence pre-populated from a C array in a single call
 *
 * Each ``asdf_sequence_of_<type>`` function allocates a new sequence attached
 * to ``file`` and appends ``size`` elements from ``arr``.  On success the
 * caller owns the returned sequence and must eventually release it with
 * `asdf_sequence_destroy` (or transfer ownership by inserting it into a
 * mapping or parent sequence).  Returns ``NULL`` on allocation failure.
 *
 * ``asdf_sequence_of_null`` creates a sequence of ``size`` null values; it
 * takes no array argument.
 *
 * ``asdf_sequence_of_string`` accepts an array of ``(str, len)`` pairs via
 * separate ``arr`` and ``lens`` pointer arguments.
 * ``asdf_sequence_of_string0`` is the null-terminated-string variant.
 *
 * All other variants mirror the corresponding ``asdf_sequence_append_<type>``
 * scalar types.
 */
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_null(asdf_file_t *file, int size);

ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_string(
    asdf_file_t *file, const char *const *arr, const size_t *lens, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_string0(
    asdf_file_t *file, const char *const *arr, int size);

ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_bool(asdf_file_t *file, const bool *arr, int size);

ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_int8(asdf_file_t *file, const int8_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_int16(
    asdf_file_t *file, const int16_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_int32(
    asdf_file_t *file, const int32_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_int64(
    asdf_file_t *file, const int64_t *arr, int size);

ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_uint8(
    asdf_file_t *file, const uint8_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_uint16(
    asdf_file_t *file, const uint16_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_uint32(
    asdf_file_t *file, const uint32_t *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_uint64(
    asdf_file_t *file, const uint64_t *arr, int size);

ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_float(asdf_file_t *file, const float *arr, int size);
ASDF_EXPORT asdf_sequence_t *asdf_sequence_of_double(
    asdf_file_t *file, const double *arr, int size);


/**
 * Remove a value from a sequence and return the removed value
 *
 * If the index is greater than the size of the sequence, nothing is changed and returns
 * ``NULL``.  Items following the removed item in the sequence are shifted down.
 *
 * :param sequence: The `asdf_sequence_t *` handle
 * :param index: The index of the item to remove; negative indices are also supported (e.g.
 *     ``asdf_sequence_pop(sequence, -1)`` removes the last item)
 * :return: The generic `asdf_value_t *` of the removed value if any, or NULL
 */
ASDF_EXPORT asdf_value_t *asdf_sequence_pop(asdf_sequence_t *sequence, int index);


/**
 * .. _value-containers:
 *
 * Generic containers
 * ------------------
 */


/**
 * Iterator handle for traversing either a mapping or a sequence
 *
 * When iterating over a mapping: ``key`` holds the current key though index
 * also tracks the position in the mapping (taken as a sequence of
 * key/value pairs).  When iterating over a sequence: ``index`` holds the
 * position and ``key`` is ``NULL``.  ``value`` is always valid after a
 * successful `asdf_container_iter_next`.
 *
 * .. warning::
 *
 *   Modifying the container while iterating over it results in undefined
 *   behavior.
 */
typedef struct {
    /** Current key (mappings only; NULL for sequences) */
    const char *key;
    /** Current index */
    int index;
    /** Current value */
    asdf_value_t *value;
} asdf_container_iter_t;

/**
 * Create a new iterator over ``container`` (mapping or sequence)
 *
 * Returns ``NULL`` if ``container`` is neither a mapping nor a sequence.
 *
 * :param container: `asdf_value_t *` of mapping or sequence type
 * :return: A new `asdf_container_iter_t *` handle, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_container_iter_t *asdf_container_iter_init(asdf_value_t *container);

/**
 * Create a new reverse iterator over ``container`` (mapping or sequence)
 *
 * Returns ``NULL`` if ``container`` is neither a mapping nor a sequence.
 *
 * :param container: `asdf_value_t *` of mapping or sequence type
 * :return: A new `asdf_container_iter_t *` handle, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_container_iter_t *asdf_container_reverse_iter_init(asdf_value_t *container);

/**
 * Advance the generic container iterator to the next element
 *
 * In most cases `asdf_mapping_iter_next` or `asdf_sequence_iter_next` are
 * preferred, but this is useful when the container type is not known at the
 * call site.
 *
 * :param iter: Pointer to the iterator handle; set to ``NULL`` on exhaustion
 * :return: ``true`` if an element was found; ``false`` when iteration is done
 */
ASDF_EXPORT bool asdf_container_iter_next(asdf_container_iter_t **iter);

/**
 * Release resources held by an in-progress container iterator
 *
 * Call this only when breaking out of iteration early.  Safe to call with
 * ``NULL``.
 *
 * :param iter: The `asdf_container_iter_t *` to destroy
 */
ASDF_EXPORT void asdf_container_iter_destroy(asdf_container_iter_t *iter);

/** Return ``true`` if ``value`` holds a container (a mapping or a sequence) */
ASDF_EXPORT bool asdf_value_is_container(asdf_value_t *value);


/**
 * Generic container size
 *
 * :param container: `asdf_value_t *` containing a mapping or a sequence
 * :return: The size of the mapping or sequence, or -1 if the value is not a
 *   container type
 */
ASDF_EXPORT int asdf_container_size(asdf_value_t *container);


/**
 * .. _value-extensions:
 *
 * Extension types
 * ---------------
 */

// Forward declaration for asdf_extension_t
typedef struct asdf_extension asdf_extension_t;

/**
 * Check if an `asdf_value_t *` has the specified extension type
 *
 * .. note::
 *
 *   This is usually wrapped by some helper utility named like ``asdf_value_is_<extension>``,
 *   such as ``asdf_value_is_ndarray``.
 *
 *   But that is equivalent to running:
 *
 *   .. code:: c
 *
 *     const asdf_extension_t *ext = asdf_extension_get(file, "tag:...");
 *     asdf_value_is_extension_type(value, ext);
 *
 * :param value: The `asdf_value_t *` handle
 * :param ext: The `asdf_extension_t *` describing the extension type
 * :return: ``true`` if ``value`` is of the given extension type, otherwise
 *   ``false``
 */
ASDF_EXPORT bool asdf_value_is_extension_type(asdf_value_t *value, const asdf_extension_t *ext);


/**
 * Cast an `asdf_value_t *` to the specified extension type
 *
 * .. note::
 *
 *   This is usually wrapped by some helper utility named like ``asdf_value_as_<extension>``,
 *   such as ``asdf_value_as_ndarray``.
 *
 *   But that is equivalent to running:
 *
 *   .. code:: c
 *
 *     asdf_ndarray_t *ndarray = NULL;
 *     const asdf_extension_t *ext = asdf_extension_get(file, "tag:...");
 *     asdf_value_as_extension_type(value, ext, &ndarray);
 *
 * :param value: The `asdf_value_t *` handle
 * :param ext: The `asdf_extension_t *` describing the extension type
 * :param out: Receives the deserialized extension object on success; the
 *   concrete type of ``*out`` is the C type associated with the extension
 * :return: `ASDF_VALUE_OK` if the value is of the extension type, otherwise
 *   `ASDF_VALUE_ERR_TYPE_MISMATCH`
 */
ASDF_EXPORT asdf_value_err_t
asdf_value_as_extension_type(asdf_value_t *value, const asdf_extension_t *ext, void **out);


/**
 * Construct a generic `asdf_value_t *` by serializing an extension object
 *
 * The low-level counterpart to the per-extension ``asdf_value_of_<extension>``
 * helpers; serializes ``obj`` according to ``ext`` into a new value owned by
 * ``file``.
 *
 * :param file: The `asdf_file_t *` that will own the returned value
 * :param obj: Pointer to the extension object to serialize
 * :param ext: The `asdf_extension_t *` describing the extension type
 * :return: A new `asdf_value_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_value_t *asdf_value_of_extension_type(
    asdf_file_t *file, const void *obj, const asdf_extension_t *ext);

/**
 * .. _value-type-generic:
 *
 * Type-generic access
 * -------------------
 */

/**
 * Given an arbitrary `asdf_value_type_t` enum member, check if the value has
 * that type.
 *
 * .. note::
 *
 *   For checking against a specific extension type it's still necessary to use
 *   `asdf_value_is_extension_type`
 *
 * :param value: The `asdf_value_t *` handle
 * :param type: The `asdf_value_type_t` to test against
 * :return: ``true`` if ``value`` is of the given type, otherwise ``false``
 */
ASDF_EXPORT bool asdf_value_is_type(asdf_value_t *value, asdf_value_type_t type);


/**
 * Retrieve the underlying value of an arbitrary `asdf_value_t` as the type
 * associated with an `asdf_value_type_t`
 *
 * The output address is passed in as a `void *`.  In the case of
 * `ASDF_VALUE_STRING` the value is always returned as a 0-terminated string.
 *
 * .. note::
 *
 *   For getting the value of a specific extension type it's still necessary to use
 *   `asdf_value_as_extension_type`
 *
 * :param value: The `asdf_value_t *` handle
 * :param type: The `asdf_value_type_t` to coerce the value to
 * :param out: Address of the output destination, whose concrete type
 *   corresponds to ``type``
 * :return: `ASDF_VALUE_OK` on success, otherwise an `asdf_value_err_t` error
 */
ASDF_EXPORT asdf_value_err_t
asdf_value_as_type(asdf_value_t *value, asdf_value_type_t type, void *out);


/**
 * .. _value-scalars:
 *
 * Scalars
 * -------
 */

/**
 * The functions below are the `asdf_value_t`-level scalar accessors, and come
 * in three families for each scalar type (``string``, ``scalar``, ``bool``,
 * ``null``, the sized integer types, ``float``, ``double``, and
 * ``timestamp``):
 *
 * * ``asdf_value_is_<type>`` -- return ``true`` if the value is of that type
 *   (following the `YAML Core Schema`_ interpretation; see :ref:`values`).
 * * ``asdf_value_as_<type>`` -- coerce the value to the corresponding C type,
 *   writing it through an output pointer and returning an `asdf_value_err_t`
 *   (``ASDF_VALUE_OK`` on success, ``ASDF_VALUE_ERR_TYPE_MISMATCH`` if the
 *   value is not of that type, and ``ASDF_VALUE_ERR_OVERFLOW`` for numeric
 *   values that do not fit the requested type).
 * * ``asdf_value_of_<type>`` -- construct a new `asdf_value_t *` from a C
 *   value, for insertion into the tree; it is owned by ``file``.
 *
 * These are the same operations performed by the file-level ``asdf_get_<type>``
 * and ``asdf_set_<type>`` functions, but acting directly on a generic
 * `asdf_value_t *` rather than looking the value up by path.  The ``string``
 * and ``scalar`` accessors have ``0``-suffixed variants
 * (e.g. ``asdf_value_as_string0``) that return a NUL-terminated string instead
 * of a pointer/length pair.
 */

ASDF_EXPORT bool asdf_value_is_string(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t
asdf_value_as_string(asdf_value_t *value, const char **out, size_t *out_len);
ASDF_EXPORT asdf_value_t *asdf_value_of_string(asdf_file_t *file, const char *value, size_t len);
ASDF_EXPORT asdf_value_err_t asdf_value_as_string0(asdf_value_t *value, const char **out);
ASDF_EXPORT asdf_value_t *asdf_value_of_string0(asdf_file_t *file, const char *value);

ASDF_EXPORT bool asdf_value_is_scalar(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t
asdf_value_as_scalar(asdf_value_t *value, const char **out, size_t *out_len);
ASDF_EXPORT asdf_value_err_t asdf_value_as_scalar0(asdf_value_t *value, const char **out);

ASDF_EXPORT bool asdf_value_is_bool(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_bool(asdf_value_t *value, bool *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_bool(asdf_file_t *file, bool value);

ASDF_EXPORT bool asdf_value_is_null(asdf_value_t *value);
ASDF_EXPORT asdf_value_t *asdf_value_of_null(asdf_file_t *file);

ASDF_EXPORT bool asdf_value_is_int(asdf_value_t *value);

ASDF_EXPORT bool asdf_value_is_int8(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_int8(asdf_value_t *value, int8_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_int8(asdf_file_t *file, int8_t value);

ASDF_EXPORT bool asdf_value_is_int16(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_int16(asdf_value_t *value, int16_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_int16(asdf_file_t *file, int16_t value);

ASDF_EXPORT bool asdf_value_is_int32(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_int32(asdf_value_t *value, int32_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_int32(asdf_file_t *file, int32_t value);

ASDF_EXPORT bool asdf_value_is_int64(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_int64(asdf_value_t *value, int64_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_int64(asdf_file_t *file, int64_t value);

ASDF_EXPORT bool asdf_value_is_uint8(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_uint8(asdf_value_t *value, uint8_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_uint8(asdf_file_t *file, uint8_t value);

ASDF_EXPORT bool asdf_value_is_uint16(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_uint16(asdf_value_t *value, uint16_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_uint16(asdf_file_t *file, uint16_t value);

ASDF_EXPORT bool asdf_value_is_uint32(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_uint32(asdf_value_t *value, uint32_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_uint32(asdf_file_t *file, uint32_t value);

ASDF_EXPORT bool asdf_value_is_uint64(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_uint64(asdf_value_t *value, uint64_t *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_uint64(asdf_file_t *file, uint64_t value);

ASDF_EXPORT bool asdf_value_is_float(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_float(asdf_value_t *value, float *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_float(asdf_file_t *file, float value);

ASDF_EXPORT bool asdf_value_is_double(asdf_value_t *value);
ASDF_EXPORT asdf_value_err_t asdf_value_as_double(asdf_value_t *value, double *out);
ASDF_EXPORT asdf_value_t *asdf_value_of_double(asdf_file_t *file, double value);

/**
 * Return ``true`` if the value is a YAML timestamp; see `ASDF_VALUE_TIMESTAMP`
 *
 * :param value: The `asdf_value_t *` handle
 * :return: ``true`` if the value is a timestamp
 */
ASDF_EXPORT bool asdf_value_is_timestamp(asdf_value_t *value);

/**
 * Read a YAML timestamp value into an `asdf_timestamp_t`
 *
 * Only YAML timestamps are read; a ``time/time`` value (`asdf_time_t`) is
 * not.
 *
 * :param value: The `asdf_value_t *` handle
 * :param out: Caller-provided `asdf_timestamp_t` to fill in
 * :return: `ASDF_VALUE_OK` on success, `ASDF_VALUE_ERR_TYPE_MISMATCH` if the
 *   value is not a timestamp, or `ASDF_VALUE_ERR_PARSE_FAILURE` if it is
 *   explicitly tagged ``!!timestamp`` but is not a valid timestamp
 */
ASDF_EXPORT asdf_value_err_t asdf_value_as_timestamp(asdf_value_t *value, asdf_timestamp_t *out);

/**
 * Create a new YAML timestamp value
 *
 * The timestamp is written as ``YYYY-MM-DDTHH:MM:SS``, followed by
 * fractional seconds (in the fewest digits needed, if ``nanoseconds`` is
 * non-zero) and then ``Z`` for UTC or the ``+HH:MM`` / ``-HH:MM`` UTC offset,
 * e.g. ``2001-12-14T21:59:43.1-05:00``.  This can be changed with the
 * `asdf_timestamp_flag_t` flags.
 *
 * :param file: The `asdf_file_t *` that will own the value
 * :param value: The timestamp to write
 * :return: A new `asdf_value_t *`, or ``NULL`` if ``value`` is invalid (e.g.
 *   its ``nanoseconds`` or ``utc_offset`` is out of range, or its year is
 *   outside 0 to 9999) or on memory allocation failure
 */
ASDF_EXPORT asdf_value_t *asdf_value_of_timestamp(asdf_file_t *file, const asdf_timestamp_t *value);

/**
 * .. _value-traversal:
 *
 * Tree traversal
 * --------------
 */

/**
 * Type definition for predicate functions used in `asdf_value_find` and
 * friends
 *
 * Simply takes an arbitrary value as `asdf_value_t *` and returns `true` if
 * the predicate matches the value.
 */
typedef bool (*asdf_value_pred_t)(asdf_value_t *value);

/**
 * Iterator handle for depth/breadth-first tree search
 *
 * After each successful call to `asdf_value_find_iter_next`, the ``value``
 * field holds the matching value and is valid until the next call to
 * `asdf_value_find_iter_next` or `asdf_find_iter_destroy`.  If the value must
 * persist further, copy it with `asdf_value_copy`.
 */
typedef struct {
    /** Current matching value */
    asdf_value_t *value;
} asdf_find_iter_t;

/**
 * Traverse the tree breadth-first starting from ``root`` and return the first
 * value matching ``pred``
 *
 * The caller owns the returned `asdf_value_t *` and must eventually destroy it
 * with `asdf_value_destroy`.  Returns ``NULL`` if no matching value was found.
 *
 * :param root: `asdf_value_t *` handle for the root node to search from
 * :param pred: A predicate function to match the value to return; see
 *   `asdf_value_pred_t`
 * :return: The first matching `asdf_value_t *`, or ``NULL`` if not found
 */
ASDF_EXPORT asdf_value_t *asdf_value_find(asdf_value_t *root, asdf_value_pred_t pred);

/**
 * Alias for `true` for use with `asdf_value_find_ex` and
 * `asdf_find_iter_init_ex` for added clarity
 */
#define ASDF_DEPTH_FIRST true


/**
 * Alias for `false` for use with `asdf_value_find_ex` and
 * `asdf_find_iter_init_ex` for added clarity
 */
#define ASDF_BREADTH_FIRST false

/**
 * Argument type of ``max_depth`` in `asdf_value_find_ex` and related
 * functions.
 *
 * .. note::
 *
 *   Formally defined as just ``int64_t``--this was changed for issue #251
 *   which points out that its original type, ``ssize_t``, is a POSIX-only
 *   extension (and arguably is not correct semantically for this use case).
 *   Defining this as ``int64_t`` is nonetheless ABI-compatible with the
 *   previous definition so is a safe and worthwhile change.
 */
typedef int64_t asdf_depth_t;


/**
 * Extended version of `asdf_value_find` with additional traversal options
 *
 * Like `asdf_value_find` but allows controlling traversal order, which
 * container types to descend into, and the maximum search depth.
 *
 * :param root: `asdf_value_t *` handle for the root node to search from
 * :param pred: A predicate function to match the value to return; see
 *   `asdf_value_pred_t`
 * :param depth_first: If ``true`` descend the tree in depth-first order;
 *   otherwise the tree is traversed breadth-first
 * :param descend_pred: Optional predicate (``NULL`` means descend into all
 *   containers) controlling which containers are descended into
 * :param max_depth: Maximum depth to descend; ``-1`` means no limit
 * :return: The first matching `asdf_value_t *`, or ``NULL`` if not found
 */
ASDF_EXPORT asdf_value_t *asdf_value_find_ex(
    asdf_value_t *root,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth);


/**
 * For use as the ``descend_pred`` argument to `asdf_value_find_ex` and
 * `asdf_find_iter_init_ex`
 *
 * Only descend into mappings (don't iterate over sequences).
 */
static inline bool asdf_find_descend_mapping_only(asdf_value_t *value) {
    return asdf_value_is_mapping(value);
}


/**
 * For use as the ``descend_pred`` argument to `asdf_value_find_ex` and
 * `asdf_find_iter_init_ex`
 *
 * Only iterate over sequences and nested sequences (don't descend into nested
 * mappings).
 */
static inline bool asdf_find_descend_sequence_only(asdf_value_t *value) {
    return asdf_value_is_sequence(value);
}


/**
 * For use as the ``descend_pred`` argument to `asdf_value_find_ex` and
 * `asdf_find_iter_init_ex`
 *
 * Equivalent to passing ``NULL``, meaning always descend into nested mappings
 * and sequences.
 */
#define asdf_find_descend_all ((asdf_value_pred_t)NULL)


/**
 * Create an iterator that traverses the tree from ``root`` breadth-first,
 * yielding values matching ``pred``
 *
 * The ``root`` must be a mapping or sequence; for scalar values use
 * `asdf_value_find` directly.
 *
 * :param root: Container `asdf_value_t *` to search from
 * :param pred: Predicate selecting which values to yield; see `asdf_value_pred_t`
 * :return: A new `asdf_find_iter_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_find_iter_t *asdf_find_iter_init(asdf_value_t *root, asdf_value_pred_t pred);


/**
 * Like `asdf_find_iter_init` with additional traversal options
 *
 * :param root: Container `asdf_value_t *` to search from
 * :param pred: Predicate selecting which values to yield
 * :param depth_first: If ``true`` traverse depth-first; otherwise breadth-first
 * :param descend_pred: Optional predicate controlling which containers to descend
 * :param max_depth: Maximum search depth; ``-1`` means no limit
 * :return: A new `asdf_find_iter_t *`, or ``NULL`` on failure
 */
ASDF_EXPORT asdf_find_iter_t *asdf_find_iter_init_ex(
    asdf_value_t *root,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth);


/**
 * Advance the find iterator to the next matching value
 *
 * On success, `asdf_find_iter_t.value` is updated.  When iteration is
 * exhausted the iterator is freed and ``*iter`` is set to ``NULL``.
 *
 * Typical usage:
 *
 * .. code:: c
 *
 *   asdf_find_iter_t *iter = asdf_find_iter_init(root, pred);
 *   while (asdf_value_find_iter_next(&iter)) {
 *       // iter->value is valid here; use asdf_value_copy if it must persist
 *   }
 *
 * :param iter: Pointer to the iterator handle; set to ``NULL`` on exhaustion
 * :return: ``true`` if a matching value was found; ``false`` when done
 */
ASDF_EXPORT bool asdf_value_find_iter_next(asdf_find_iter_t **iter);


/**
 * Release resources held by an in-progress find iterator
 *
 * Call this only when breaking out of iteration early.  Safe to call with
 * ``NULL``.
 *
 * :param iter: The `asdf_find_iter_t *` to destroy
 */
ASDF_EXPORT void asdf_find_iter_destroy(asdf_find_iter_t *iter);


/**
 * .. _value-timestamps:
 *
 * Timestamps
 * ----------
 *
 * Helpers for creating and converting `asdf_timestamp_t` values.  Timestamps
 * are read and written like other scalars, with `asdf_value_as_timestamp` /
 * `asdf_value_of_timestamp` and the file-level `asdf_get_timestamp` /
 * `asdf_set_timestamp`.
 *
 * For example, to write the local time 2026-12-15 14:30:00 in UTC+02:00::
 *
 *   struct tm wall = {
 *       .tm_year = 2025 - 1900, .tm_mon = 12 - 1, .tm_mday = 15,
 *       .tm_hour = 14, .tm_min = 30,
 *   };
 *   asdf_timestamp_t ts;
 *
 *   if (asdf_timestamp_from_tm(&ts, &wall, 0, ASDF_UTC_OFFSET(2)) == 0)
 *       asdf_set_timestamp(file, "observed", &ts);
 *
 * which writes ``observed: 2025-06-01T14:30:00+02:00``.
 *
 * Time zones are given only as fixed UTC offsets; there is no support for
 * named time zones or daylight saving time rules.
 */

/**
 * Flags for `asdf_timestamp_t` describing how a timestamp scalar is
 * formatted
 *
 * The existing flags only affect the textual form of the timestamp, not the
 * time instant it represents.  This can be ignored by most users unless they
 * have particular timestamp-formatting requirements; it does, however, allow
 * timestamps to be round-tripped without loss.
 *
 * .. version-added:: 0.4
 */
typedef enum {
    /**
     * The timestamp is a date only, e.g. ``2002-12-14``, which YAML defines
     * as midnight UTC on that date.  The time of day and UTC offset are not
     * written.
     */
    ASDF_TIMESTAMP_DATE_ONLY = 1 << 0,
    /**
     * No UTC offset is written (YAML then defines the time to be in UTC).
     * When not set a ``Z`` or ``+HH:MM`` / ``-HH:MM`` offset is written.
     */
    ASDF_TIMESTAMP_NO_TZ = 1 << 1,
} asdf_timestamp_flag_t;


/**
 * A YAML timestamp: a calendar date and time of day, with optional
 * fractional seconds and UTC offset
 *
 * This is the C representation of values of type `ASDF_VALUE_TIMESTAMP`.  It
 * is a plain struct, owned by the caller; reading a timestamp fills one in
 * (`asdf_value_as_timestamp`) and writing one takes a pointer to it
 * (`asdf_value_of_timestamp`).
 *
 * The instant is always stored relative to UTC, in ``seconds`` and
 * ``nanoseconds``.  The ``utc_offset`` and ``flags`` only record how the
 * timestamp was written, so that it can be written again the same way.  For
 * example ``2001-12-14T21:59:43.10-05:00`` has the same ``seconds`` and
 * ``nanoseconds`` as ``2001-12-15T02:59:43.1Z``, and ``utc_offset`` of
 * ``-18000``.
 *
 * A zero-initialized `asdf_timestamp_t` is 1970-01-01T00:00:00Z.  To build a
 * timestamp from a local date and time, rather than from a UTC time, use
 * `asdf_timestamp_from_tm`.
 *
 * Leap seconds are not counted, as in POSIX time; a time of ``23:59:60`` is
 * read as the first second of the next day.
 *
 * .. version-added:: 0.4
 */
typedef struct asdf_timestamp_t {
    /** Seconds since 1970-01-01T00:00:00Z, not counting leap seconds */
    int64_t seconds;
    /** Nanoseconds past ``seconds``, from 0 to 999999999 */
    int32_t nanoseconds;
    /**
     * UTC offset of the timestamp as written, in seconds east of UTC (e.g.
     * ``-18000`` for ``-05:00``); must be a whole number of minutes.  See
     * `ASDF_UTC_OFFSET`.
     */
    int32_t utc_offset;
    /** Bitwise OR of `asdf_timestamp_flag_t` values */
    uint32_t flags;
} asdf_timestamp_t;


/**
 * Return a UTC offset in seconds, as used by `asdf_timestamp_t`, from hours
 * and minutes
 *
 * The minutes take the sign of the hours, so ``ASDF_UTC_OFFSET(-3, 30)`` is
 * the offset ``-03:30``.  For offsets less than an hour west of UTC pass a
 * negative number of minutes, e.g. ``ASDF_UTC_OFFSET(0, -30)``.
 *
 * .. version-added:: 0.4
 */
#define ASDF_UTC_OFFSET(hours, minutes) \
    ((int32_t)(((hours) * 3600) + (((hours) < 0 ? -1 : 1) * (minutes) * 60)))


/**
 * Fill in a timestamp from a decomposed date/time at a given UTC offset
 *
 * ``wall`` is the local date and time ("wall clock" time) at ``utc_offset``;
 * it is converted to UTC in the internal representation, and ``utc_offset`` is
 * recorded so the timestamp is written with the same local time.  Only the
 * ``tm_year``, ``tm_mon``, ``tm_mday``, ``tm_hour``, ``tm_min`` and
 * ``tm_sec`` fields of ``wall`` are used.  As with `mktime`, out-of-range
 * field values are normalized (e.g. ``tm_mday = 32`` in January is
 * February 1).  ``out->flags`` is set to ``0``.
 *
 * :param out: The timestamp to fill in
 * :param wall: The local date and time
 * :param nanoseconds: Fractional seconds, from 0 to 999999999
 * :param utc_offset: The UTC offset of ``wall`` in seconds east of UTC (see
 *   `ASDF_UTC_OFFSET`), less than 24 hours and a whole number of minutes; use
 *   ``0`` if ``wall`` is already in UTC
 * :return: ``0`` on success, or ``-1`` if an argument is out of range
 *
 * .. version-added:: 0.4
 */
ASDF_EXPORT int asdf_timestamp_from_tm(
    asdf_timestamp_t *out, const struct tm *wall, int32_t nanoseconds, int32_t utc_offset);

/**
 * Convert a timestamp to a broken-down date and time
 *
 * :param timestamp: The timestamp to convert
 * :param out: The `struct tm` to fill in; ``tm_isdst`` is always ``0``
 * :param local: If ``true``, ``out`` is the local time at the timestamp's
 *   ``utc_offset``; otherwise it is UTC
 * :return: ``0`` on success, or ``-1`` if the year does not fit in
 *   ``tm_year``
 *
 * .. version-added:: 0.4
 */
ASDF_EXPORT int asdf_timestamp_to_tm(const asdf_timestamp_t *timestamp, struct tm *out, bool local);

/**
 * Fill in a timestamp from a `struct timespec`, e.g. from `timespec_get`
 *
 * ``out`` is UTC (``utc_offset`` and ``flags`` are ``0``).
 *
 * :param out: The timestamp to fill in
 * :param spec: The time since 1970-01-01T00:00:00Z
 * :return: ``0`` on success, or ``-1`` if ``spec->tv_nsec`` is out of range
 *
 * .. version-added:: 0.4
 */
ASDF_EXPORT int asdf_timestamp_from_timespec(asdf_timestamp_t *out, const struct timespec *spec);

/**
 * Convert a timestamp to a `struct timespec`
 *
 * :param timestamp: The timestamp to convert
 * :param out: The `struct timespec` to fill in
 * :return: ``0`` on success, or ``-1`` if the time does not fit in a
 *   ``time_t``
 *
 * .. version-added:: 0.4
 */
ASDF_EXPORT int asdf_timestamp_to_timespec(const asdf_timestamp_t *timestamp, struct timespec *out);

/**
 * Fill in a timestamp with the current system time, in UTC
 *
 * :param out: The timestamp to fill in
 * :return: ``0`` on success, or ``-1`` if the system time is not available
 *
 * .. version-added:: 0.4
 */
ASDF_EXPORT int asdf_timestamp_now(asdf_timestamp_t *out);

ASDF_END_DECLS

#endif /* ASDF_VALUE_H */
