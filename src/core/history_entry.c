#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <string.h>

#include "../error.h"
#include "../file.h"
#include "../log.h"
#include "../time/util.h"
#include "../util.h"
#include "../value.h"

#include "asdf.h"
#include "history_entry.h"
#include "software.h"


#define ASDF_CORE_HISTORY_ENTRY_TAG ASDF_CORE_TAG_PREFIX "history_entry-1.0.0"


static asdf_value_t *asdf_history_entry_serialize(
    asdf_file_t *file,
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    const void *obj,
    UNUSED(const void *userdata)) {

    if (UNLIKELY(!file || !obj))
        return NULL;

    const asdf_history_entry_t *entry = obj;
    asdf_mapping_t *entry_map = NULL;
    asdf_value_t *value = NULL;
    asdf_value_err_t err = ASDF_VALUE_ERR_EMIT_FAILURE;
    asdf_value_t *software_val = NULL;
    asdf_sequence_t *software_seq = NULL;
    size_t software_count = 0;
    const asdf_software_t **softwarep = entry->software;

    if (softwarep) {
        while (*(softwarep++) != NULL)
            software_count++;
    }

    if (software_count == 1) {
        software_val = asdf_value_of_software(file, *entry->software);
    } else if (software_count > 1) {
        software_seq = asdf_sequence_create(file);

        if (!software_seq)
            goto cleanup;

        softwarep = entry->software;
        while (*softwarep != NULL) {
            software_val = asdf_value_of_software(file, *softwarep);

            if (software_val != NULL)
                err = asdf_sequence_append(software_seq, software_val);

            softwarep++;
        }

        software_val = asdf_value_of_sequence(software_seq);
    }

    if (!software_val)
        ASDF_LOG(
            file,
            ASDF_LOG_WARN,
            ASDF_CORE_HISTORY_ENTRY_TAG " should have at least one software entry");

    entry_map = asdf_mapping_create(file);

    if (UNLIKELY(!entry_map))
        goto cleanup;

    err = asdf_mapping_set_string0(
        entry_map, "description", entry->description ? entry->description : "");

    if (UNLIKELY(err != ASDF_VALUE_OK))
        goto cleanup;

    if (entry->time) {
        err = asdf_mapping_set_timestamp(entry_map, "time", entry->time);

        if (UNLIKELY(err != ASDF_VALUE_OK))
            goto cleanup;
    }

    if (software_val)
        err = asdf_mapping_set(entry_map, "software", software_val);

    if (UNLIKELY(err != ASDF_VALUE_OK))
        goto cleanup;

    value = asdf_value_of_mapping(entry_map);
cleanup:
    if (UNLIKELY(err != ASDF_VALUE_OK)) {
        asdf_value_destroy(software_val);
        asdf_mapping_destroy(entry_map);
    }
    return value;
}


static asdf_software_t **asdf_history_entry_deserialize_software(asdf_value_t *value) {
    asdf_sequence_t *software_seq = NULL;

    if (asdf_value_as_sequence(value, &software_seq) != ASDF_VALUE_OK) {
        // Optimistically allocate enough for one entry and the NULL terminator, though if the
        // software entry is invalid the first entry will also be NULL
        asdf_software_t **software = (asdf_software_t **)calloc(2, sizeof(asdf_software_t *));

        if (!software) {
            ASDF_ERROR_OOM(value->file);
            return NULL;
        }

        if (ASDF_VALUE_OK != asdf_value_as_software(value, &software[0]))
            ASDF_LOG(
                value->file, ASDF_LOG_WARN, "ignoring invalid software entry in history_entry");
        return software;
    }

    // Case where it's an array
    int n_entries = asdf_sequence_size(software_seq);

    if (n_entries < 0)
        return NULL;

    asdf_software_t **software = (asdf_software_t **)calloc(
        n_entries + 1, sizeof(asdf_software_t *));

    if (!software) {
        ASDF_ERROR_OOM(value->file);
        return NULL;
    }

    asdf_software_t **software_p = software;
    asdf_sequence_iter_t *iter = asdf_sequence_iter_init(software_seq);
    while (asdf_sequence_iter_next(&iter)) {
        if (ASDF_VALUE_OK == asdf_value_as_software(iter->value, software_p))
            software_p++;
        else
            ASDF_LOG(
                value->file, ASDF_LOG_WARN, "ignoring invalid software entry in history_entry");
    }

    return software;
}


static void asdf_history_entry_deinit_impl(void *value) {
    if (!value)
        return;

    asdf_history_entry_t *entry = value;

    free((void *)entry->description);
    free((void *)entry->time);

    if (entry->software) {
        for (asdf_software_t **sp = (asdf_software_t **)entry->software; *sp; ++sp) {
            asdf_software_destroy(*sp);
        }
        free((void *)entry->software);
    }

    ZERO_MEMORY(entry, sizeof(*entry));
}


/**
 * Read the ``time`` property as a timestamp
 *
 * Python asdf writes this as a string (``time: ! '2025-07-23 11:56:15+00:00'``)
 * rather than a plain YAML timestamp, so strings in timestamp format are also
 * accepted.
 */
static bool asdf_history_entry_deserialize_time(asdf_value_t *value, asdf_timestamp_t *out) {
    const char *str = NULL;
    size_t len = 0;

    if (ASDF_VALUE_OK == asdf_value_as_timestamp(value, out))
        return true;

    if (ASDF_VALUE_OK != asdf_value_as_string(value, &str, &len))
        return false;

    return asdf_time_parse_timestamp(str, len, out);
}


static asdf_value_err_t asdf_history_entry_deserialize(
    asdf_value_t *value, UNUSED(const void *userdata), void **out) {
    asdf_value_err_t err = ASDF_VALUE_ERR_PARSE_FAILURE;
    asdf_value_t *prop = NULL;
    const char *description = NULL;
    asdf_timestamp_t *time = NULL;
    asdf_software_t **software = NULL;
    asdf_mapping_t *entry_map = NULL;
    asdf_history_entry_t *entry = NULL;

    if (asdf_value_as_mapping(value, &entry_map) != ASDF_VALUE_OK)
        goto failure;

    /* The description field is the only required */
    prop = asdf_mapping_get(entry_map, "description");
    if (!prop)
        goto failure;

    entry = calloc(1, sizeof(asdf_history_entry_t));

    if (!entry) {
        err = ASDF_VALUE_ERR_OOM;
        goto failure;
    }

    if (ASDF_VALUE_OK != asdf_value_as_string0(prop, &description))
        goto failure;

    asdf_value_destroy(prop);

    prop = asdf_mapping_get(entry_map, "time");

    if (prop) {
        time = calloc(1, sizeof(asdf_timestamp_t));

        if (!time) {
            err = ASDF_VALUE_ERR_OOM;
            goto failure;
        }

        if (!asdf_history_entry_deserialize_time(prop, time)) {
#ifdef ASDF_LOG_ENABLED
            const char *time_str = NULL;

            if (ASDF_VALUE_OK != asdf_value_as_scalar0(prop, &time_str)) {
                time_str = "<unreadable>";
            }
            ASDF_LOG(
                value->file, ASDF_LOG_WARN, "ignoring invalid time %s in history_entry", time_str);
#endif
            free(time);
            time = NULL;
        }

        entry->time = time;
        asdf_value_destroy(prop);
        prop = NULL;
    }


    /* Software can be either an array of software or a single entry, but here it is always
     * returned as a NULL-terminated array of asdf_software_t *
     */
    prop = asdf_mapping_get(entry_map, "software");

    if (prop) {
        software = asdf_history_entry_deserialize_software(prop);
    }

    asdf_value_destroy(prop);
    prop = NULL;

    entry->description = strdup(description);
    entry->software = (const asdf_software_t **)software;
    *out = entry;

    return ASDF_VALUE_OK;
failure:
    asdf_history_entry_deinit_impl(entry);
    free(entry);
    asdf_value_destroy(prop);
    free((void *)software);
    return err;
}


static bool asdf_history_entry_copy_impl(asdf_file_t *file, const void *src, void *dst) {
    const asdf_history_entry_t *entry = src;
    asdf_history_entry_t *copy = dst;

    if (entry->description) {
        copy->description = strdup(entry->description);

        if (!copy->description)
            return false;
    }

    if (entry->time) {
        copy->time = malloc(sizeof(asdf_timestamp_t));

        if (!copy->time)
            return false;

        memcpy((asdf_timestamp_t *)copy->time, entry->time, sizeof(asdf_timestamp_t));
    }

    if (entry->software) {
        copy->software = (const asdf_software_t **)asdf_software_array_copy(file, entry->software);

        if (!copy->software)
            return false;
    }

    return true;
}


/* Define the extension for the core/history_entry-1.0.0 schema
 *
 */
static const asdf_extension_vtab_t asdf_history_entry_vtab = {
    .serialize = asdf_history_entry_serialize,
    .deserialize = asdf_history_entry_deserialize,
    .copy = asdf_history_entry_copy_impl,
    .deinit = asdf_history_entry_deinit_impl,
};


// clang-format off
ASDF_REGISTER_EXTENSION(
    history_entry,
    asdf_history_entry_t,
    &libasdf_software,
    &asdf_history_entry_vtab,
    NULL,
    ASDF_CORE_HISTORY_ENTRY_TAG);
// clang-format on
