#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "block.h"
#include "context.h"
#include "core/asdf.h"
#include "core/software.h"
#include "emitter.h"
#include "error.h"
#include "event.h"
#include "file.h"
#include "log.h"
#include "parser.h"
#include "stream.h"
#include "types/asdf_block_info_vec.h"
#include "util.h"
#include "value.h"
#include "yaml.h"


static const asdf_config_t asdf_config_default = {
    /* Basic parser settings for high-level file interface: ignore individual YAML events and
     * just store the tree in memory to parse into a fy_document later */
    .parser = {.flags = ASDF_PARSER_OPT_BUFFER_TREE},
    .emitter = ASDF_EMITTER_CFG_DEFAULT,
    .log = {.handler = asdf_log_default_handler}};


/**
 * Override the default config value (which should always be some form of 0) if the
 * user-provided value is non-zero.
 *
 * This might not be sustainable if any config options ever have 0 as a valid value
 * that the user might want to override though, in which case we'll have to probably
 * change the configuration API, but this is OK for now.
 */
#define ASDF_CONFIG_OVERRIDE(config, user_config, option, default) \
    do { \
        if ((user_config)->option != default) \
            (config)->option = (user_config)->option; \
    } while (0)


static asdf_config_t *asdf_config_build(asdf_config_t *user_config) {
    asdf_config_t *config = malloc(sizeof(asdf_config_t));

    if (!config) {
        asdf_global_context_t *ctx = asdf_global_context_get();
        ASDF_ERROR_OOM(ctx);
        return NULL;
    }

    memcpy(config, &asdf_config_default, sizeof(asdf_config_t));
    config->log.stream = stderr;
    config->emitter
        .inline_ndarray_warning_thresh = ASDF_EMITTER_CFG_INLINE_NDARRAY_WARNING_THRESH_DEFAULT;

    if (user_config) {
        ASDF_CONFIG_OVERRIDE(config, user_config, log.stream, stderr);
        ASDF_CONFIG_OVERRIDE(config, user_config, log.level, ASDF_LOG_DEFAULT);
        ASDF_CONFIG_OVERRIDE(config, user_config, log.fields, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, log.no_color, false);
        ASDF_CONFIG_OVERRIDE(config, user_config, log.handler, NULL);
        ASDF_CONFIG_OVERRIDE(config, user_config, log.handler_userdata, NULL);
        ASDF_CONFIG_OVERRIDE(config, user_config, parser.flags, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, emitter.flags, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, emitter.tag_handles, NULL);
        ASDF_CONFIG_OVERRIDE(config, user_config, emitter.inline_ndarray_warning_thresh, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, emitter.array_storage, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, decomp.mode, ASDF_BLOCK_DECOMP_MODE_AUTO);
        ASDF_CONFIG_OVERRIDE(config, user_config, decomp.max_memory_bytes, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, decomp.max_memory_threshold, 0.0);
        ASDF_CONFIG_OVERRIDE(config, user_config, decomp.chunk_size, 0);
        ASDF_CONFIG_OVERRIDE(config, user_config, decomp.tmp_dir, NULL);
    }

    // The parser config has its own log config internally; this is used mostly just
    // for internal testing purposes and should not generally be set by users
    if (!config->parser.log)
        config->parser.log = &config->log;

    return config;
}


static void asdf_config_validate(asdf_file_t *file) {
    double max_memory_threshold = file->config->decomp.max_memory_threshold;
    if (max_memory_threshold < 0.0 || max_memory_threshold > 1.0 || isnan(max_memory_threshold)) {
        ASDF_LOG(
            file,
            ASDF_LOG_WARN,
            "invalid config value for decomp.max_memory_threshold; the setting will be disabled "
            "(expected >=0.0 and <= 1.0, got %g)",
            max_memory_threshold);
        file->config->decomp.max_memory_threshold = 0.0;
    }
#ifndef HAVE_STATGRAB
    if (max_memory_threshold > 0.0) {
        ASDF_LOG(
            file,
            ASDF_LOG_WARN,
            "decomp.max_memory_threshold set to %g, but libasdf was compiled without libstatgrab "
            "support to detect available memory; the setting will be disabled",
            max_memory_threshold);
        file->config->decomp.max_memory_threshold = 0.0;
    }
#endif
#ifndef ASDF_BLOCK_DECOMP_LAZY_AVAILABLE
    asdf_block_decomp_mode_t mode = file->config->decomp.mode;
    switch (mode) {
    case ASDF_BLOCK_DECOMP_MODE_AUTO:
        // Lazy mode not a available, just set to eager
        file->config->decomp.mode = ASDF_BLOCK_DECOMP_MODE_EAGER;
        break;
    case ASDF_BLOCK_DECOMP_MODE_EAGER:
        break;
    case ASDF_BLOCK_DECOMP_MODE_LAZY:
        ASDF_LOG(
            file,
            ASDF_LOG_WARN,
            "decomp.mode is set to lazy but this is only available currently on Linux; eager "
            "decompression will be used instead");
        file->config->decomp.mode = ASDF_BLOCK_DECOMP_MODE_EAGER;
    }
#endif
}


/* Internal helper to allocate and set up a new asdf_file_t */
static asdf_file_t *asdf_file_create(asdf_config_t *user_config, asdf_file_mode_t mode) {
    if (mode == ASDF_FILE_MODE_INVALID)
        return NULL;

    /* Try to allocate asdf_file_t object, returns NULL on memory allocation failure*/
    asdf_file_t *file = calloc(1, sizeof(asdf_file_t));

    if (UNLIKELY(!file))
        return NULL;

    asdf_config_t *config = asdf_config_build(user_config);

    if (UNLIKELY(!config)) {
        free(file);
        return NULL;
    }

    file->config = config;
    file->mode = mode;
    file->base.ctx = asdf_context_create(&config->log);
    asdf_config_validate(file);
    // Initialize the tag map
    asdf_str_map_reserve(&file->tag_map, ASDF_FILE_TAG_MAP_DEFAULT_SIZE);
    /* Now we can start cooking */
    return file;
}


asdf_parser_t *asdf_file_parser(asdf_file_t *file) {
    if (UNLIKELY(!file))
        return NULL;

    if (!file->stream)
        return NULL;

    if (file->parser)
        return file->parser;

    asdf_parser_t *parser = asdf_parser_create_ctx(file->base.ctx, &file->config->parser);
    asdf_parser_set_input_stream(parser, file->stream);
    file->parser = parser;
    return parser;
}


static asdf_emitter_t *asdf_file_emitter(asdf_file_t *file) {
    if (!file)
        return NULL;

    if (file->emitter)
        return file->emitter;

    asdf_emitter_t *emitter = asdf_emitter_create(file, &file->config->emitter);

    if (UNLIKELY(!emitter))
        return NULL;

    file->emitter = emitter;
    return emitter;
}


static asdf_file_mode_t asdf_file_mode_parse(const char *mode) {
    if ((0 == strcasecmp(mode, "r")))
        return ASDF_FILE_MODE_READ_ONLY;

    if ((0 == strcasecmp(mode, "w")))
        return ASDF_FILE_MODE_WRITE_ONLY;

    if ((0 == strcasecmp(mode, "rw")))
        return ASDF_FILE_MODE_READ_WRITE;

    ASDF_ERROR_COMMON(NULL, ASDF_ERR_INVALID_ARGUMENT, "mode", mode);
    return ASDF_FILE_MODE_INVALID;
}


// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
asdf_file_t *asdf_open_file_ex(const char *filename, const char *mode, asdf_config_t *config) {
    asdf_file_t *file = asdf_file_create(config, asdf_file_mode_parse(mode));

    if (UNLIKELY(!file))
        return NULL;

    if (file->mode != ASDF_FILE_MODE_WRITE_ONLY) {
        asdf_stream_t *stream = asdf_stream_from_file(
            file->base.ctx, filename, file->mode != ASDF_FILE_MODE_READ_ONLY);

        if (!stream) {
            // Copy the stream error to the global context
            asdf_context_error_copy(NULL, file->base.ctx);
            goto failure;
        }

        file->stream = stream;
    }

    return file;

failure:
    asdf_close(file);
    return NULL;
}


asdf_file_t *asdf_open_fp_ex(FILE *fp, const char *filename, asdf_config_t *config) {
    // TODO: (#102): Currently only supports read mode
    asdf_file_t *file = asdf_file_create(config, ASDF_FILE_MODE_READ_ONLY);

    if (!file)
        return NULL;

    // TODO: Determine if writeable
    asdf_stream_t *stream = asdf_stream_from_fp(file->base.ctx, fp, filename, false);
    file->stream = stream;
    return file;
}


asdf_file_t *asdf_open_mem_ex(const void *buf, size_t size, asdf_config_t *config) {
    // TODO: (#102): Currently only supports read mode
    asdf_file_t *file = asdf_file_create(config, ASDF_FILE_MODE_READ_WRITE);

    if (!file)
        return NULL;

    if (buf) {
        asdf_stream_t *stream = asdf_stream_from_memory(file->base.ctx, buf, size);
        file->stream = stream;
    }

    return file;
}


void asdf_file_write_cleanup_add(asdf_file_t *file, void (*callback)(void *), void *data) {
    asdf_write_cleanup_t *node = calloc(1, sizeof(asdf_write_cleanup_t));

    if (UNLIKELY(!node)) {
        ASDF_ERROR_OOM(file);
        return;
    }

    node->callback = callback;
    node->data = data;
    node->next = file->write_cleanups;
    file->write_cleanups = node;
}


void asdf_file_run_write_cleanups(asdf_file_t *file) {
    asdf_write_cleanup_t *node = file->write_cleanups;

    while (node) {
        asdf_write_cleanup_t *next = node->next;
        node->callback(node->data);
        free(node);
        node = next;
    }

    file->write_cleanups = NULL;
}


int asdf_write_to_file(asdf_file_t *file, const char *filename) {
    if (UNLIKELY(!file))
        return -1;

    asdf_emitter_t *emitter = asdf_file_emitter(file);

    if (!emitter)
        return -1;

    int ret = asdf_emitter_set_output_file(emitter, filename);

    if (ret != 0)
        goto cleanup;

    if (asdf_emitter_emit(file->emitter) == ASDF_EMITTER_STATE_ERROR) {
        ret = -1;
        goto cleanup;
    }

    ret = 0;
cleanup:
    asdf_file_run_write_cleanups(file);
    asdf_emitter_destroy(emitter);
    file->emitter = NULL;
    return ret;
}


int asdf_write_to_fp(asdf_file_t *file, FILE *fp) {
    if (UNLIKELY(!file))
        return -1;

    asdf_emitter_t *emitter = asdf_file_emitter(file);

    if (!emitter)
        return -1;

    int ret = asdf_emitter_set_output_fp(emitter, fp);

    if (ret != 0)
        goto cleanup;

    if (asdf_emitter_emit(file->emitter) == ASDF_EMITTER_STATE_ERROR) {
        ret = -1;
        goto cleanup;
    }

    ret = 0;
cleanup:
    asdf_file_run_write_cleanups(file);
    asdf_emitter_destroy(emitter);
    file->emitter = NULL;
    return ret;
}


static size_t asdf_file_estimate_blocks_size(asdf_file_t *file) {
    size_t n_bytes = 0;
    isize n_blocks = asdf_block_info_vec_size(&file->blocks);

    for (isize idx = 0; idx < n_blocks; idx++) {
        const asdf_block_info_t *block_info = asdf_block_info_vec_at(&file->blocks, idx);
        if (block_info->write_compressor != NULL)
            continue; /* compressed size unknown upfront; stream handles reallocs */
        /* allocated_size is 0 unless the caller reserved extra space; fall back
         * to the (uncompressed) data_size for the estimate in that case */
        uint64_t block_size = block_info->header.allocated_size;
        if (block_size == 0)
            block_size = block_info->header.data_size;
        n_bytes += block_size + ASDF_BLOCK_MAGIC_SIZE + 2;
    }

    return n_bytes;
}


int asdf_write_to_mem(asdf_file_t *file, void **buf, size_t *size) {
    if (UNLIKELY(!file || !buf))
        return -1;

    asdf_emitter_t *emitter = asdf_file_emitter(file);

    if (!emitter)
        return -1;

    bool do_alloc = false;
    size_t blocks_size = 0;
    size_t alloc_size = 0;
    void *alloc_buf = NULL;
    int ret = 0;

    if (*buf) {
        if (UNLIKELY(!size))
            return -1;

        alloc_size = *size;
        alloc_buf = *buf;
    } else {
        do_alloc = true;
        /* We don't know exactly how many bytes we need to allocate for the
         * file yet but we can make some reasonable guesses:
         *
         * - enough for each binary block
         * - an initial page for the tree
         * - a page for the block index if enabled
         *
         * Then we write up through the tree--that will give us some idea
         * of how much we really need and immediately reallocate if needed
         *
         * TODO: In the case of compressed blocks we don't currently make any estimate;
         * that could be fixed later, maybe, within the emitter, especially if we
         * gave it more information about what stream type it's using.
         */
        bool emit_block_index = (file->config->emitter.flags & ASDF_EMITTER_OPT_NO_BLOCK_INDEX) !=
                                ASDF_EMITTER_OPT_NO_BLOCK_INDEX;
        blocks_size = asdf_file_estimate_blocks_size(file);
        alloc_size = (sysconf(_SC_PAGE_SIZE) * (emit_block_index ? 2 : 1)) + blocks_size;

        alloc_buf = malloc(alloc_size);

        if (!alloc_buf) {
            ASDF_ERROR_OOM(file);
            ret = -1;
            goto cleanup;
        }
    }

    if (do_alloc) {
        /* alloc_buf and alloc_size are kept in sync by the malloc stream on
         * every internal realloc, so they always reflect the live buffer */
        ret = asdf_emitter_set_output_malloc(emitter, &alloc_buf, &alloc_size);
        if (asdf_emitter_emit_until(emitter, ASDF_EMITTER_STATE_BLOCKS) ==
            ASDF_EMITTER_STATE_BLOCKS) {
            off_t offset = asdf_stream_tell(emitter->stream);
            // How much did we really write?
            if (offset >= 0 && (alloc_size - (size_t)offset) < blocks_size) {
                // Go ahead and realloc again with enough additional space for the blocks
                size_t new_size = alloc_size + blocks_size - (size_t)offset;
                void *new_buf = realloc(alloc_buf, new_size);

                if (!new_buf) {
                    ASDF_ERROR_OOM(file);
                    free(alloc_buf);
                    goto cleanup;
                }

                alloc_buf = new_buf;
                alloc_size = new_size;
                ret = asdf_emitter_set_output_malloc(emitter, &alloc_buf, &alloc_size);
                /* Seek to offset so blocks are appended after the already-written YAML
                 * rather than overwriting it from position 0 */
                if (ret == 0)
                    ret = asdf_stream_seek(emitter->stream, offset, SEEK_SET);
            }
        }
    } else {
        ret = asdf_emitter_set_output_mem(emitter, alloc_buf, alloc_size);
    }

    if (ret != 0)
        goto cleanup;

    if (asdf_emitter_emit(emitter) == ASDF_EMITTER_STATE_ERROR) {
        ret = -1;
        goto cleanup;
    }

    // Fill any unused part of the buffer with zeros to be on the safe side,
    // so any trailing bytes aren't garbage
    off_t offset = asdf_stream_tell(emitter->stream);

    if (offset >= 0 && (size_t)offset < alloc_size)
        memset((uint8_t *)alloc_buf + offset, 0, alloc_size - offset);

    ret = 0;

    if (do_alloc && size) {
        *buf = alloc_buf;
        *size = alloc_size;
    }
cleanup:
    asdf_file_run_write_cleanups(file);
    asdf_emitter_destroy(emitter);
    file->emitter = NULL;
    return ret;
}


void asdf_close(asdf_file_t *file) {
    if (!file)
        return;

    asdf_file_run_write_cleanups(file);
    fy_document_destroy(file->tree);
    asdf_emitter_destroy(file->emitter);
    asdf_parser_destroy(file->parser);
    /* Free any heap-owned in-memory block data before dropping the vector */
    for (asdf_block_info_vec_iter_t it = asdf_block_info_vec_begin(&file->blocks); it.ref;
         asdf_block_info_vec_next(&it))
        asdf_block_info_deinit(it.ref);
    asdf_block_info_vec_drop(&file->blocks);
    asdf_str_map_drop(&file->tag_map);
    asdf_stream_close(file->stream);
    // Clean up the asdf_library override if any
    asdf_software_destroy(file->asdf_library);
    // Clean up any appended history entries
    if (file->history_entries) {
        asdf_history_entry_t **entryp = file->history_entries;
        while (*entryp) {
            asdf_history_entry_destroy(*entryp);
            entryp++;
        }
        free((void *)file->history_entries);
    }
    asdf_context_release(file->base.ctx);
    /* Clean up */
    free(file->config);
    ZERO_MEMORY(file, sizeof(asdf_file_t));
    free(file);
}


const char *asdf_error(asdf_file_t *file) {
    asdf_base_t *base = (asdf_base_t *)file;

    if (!base) {
        // Return errors from the global context
        base = (asdf_base_t *)asdf_global_context_get();

        if (!base) {
            asdf_log_fallback(
                ASDF_LOG_FATAL,
                __FILE__,
                __LINE__,
                "libasdf global context not initialized; the library is in an "
                "undefined state");
            return NULL;
        }
    }
    return ASDF_ERROR_GET(base);
}


asdf_error_code_t asdf_error_code(asdf_file_t *file) {
    asdf_base_t *base = (asdf_base_t *)file;

    if (!base) {
        base = (asdf_base_t *)asdf_global_context_get();
        if (!base)
            return ASDF_ERR_NONE;
    }
    return ASDF_ERROR_CODE_GET(base);
}


int asdf_error_errno(asdf_file_t *file) {
    asdf_base_t *base = (asdf_base_t *)file;

    if (!base) {
        base = (asdf_base_t *)asdf_global_context_get();
        if (!base)
            return 0;
    }
    return asdf_context_saved_errno_get(base->ctx);
}


struct fy_document *asdf_file_tree_document_create_default(asdf_file_t *file) {
    struct fy_document *tree = asdf_yaml_create_empty_document(file->config);
    const char *tag = NULL;

    if (UNLIKELY(!tree))
        goto failure;

    // Create the default document root
    struct fy_node *root = fy_node_create_mapping(tree);

    if (!root)
        goto failure;

    tag = asdf_file_tag_normalize(file, ASDF_CORE_ASDF_TAG);

    if (!tag)
        goto failure;

    if (fy_node_set_tag(root, tag, FY_NT) != 0)
        goto failure;

    if (fy_document_set_root(tree, root) != 0)
        goto failure;

    return tree;
failure:
    ASDF_ERROR_OOM(file);
    fy_document_destroy(tree);
    return NULL;
}


struct fy_document *asdf_file_tree_document(asdf_file_t *file) {
    if (!file)
        return NULL;

    if (file->tree)
        /* Already exists and ready to go */
        return file->tree;

    asdf_parser_t *parser = asdf_file_parser(file);

    // If no parser (e.g. we are in write-only mode) create a new empty document
    if (!parser) {
        file->tree = asdf_file_tree_document_create_default(file);
        return file->tree;
    }

    if (UNLIKELY(0 == parser->tree.has_tree))
        return NULL;

    asdf_event_t *event = NULL;

    if (parser->tree.has_tree < 0) {
        /* We have to run the parser until the tree is found or we hit a block or eof (no tree) */
        while ((event = asdf_event_iterate(parser))) {
            asdf_event_type_t event_type = asdf_event_type(event);
            switch (event_type) {
            case ASDF_TREE_END_EVENT:
                goto has_tree;
            case ASDF_BLOCK_EVENT:
            case ASDF_END_EVENT:
                asdf_event_free(parser, event);
                return NULL;
            default:
                break;
            }
        }

        return NULL;
    }
has_tree:
    asdf_event_free(parser, event);

    if (parser->tree.has_tree < 1 || parser->tree.buf == NULL) {
        ASDF_LOG(
            file,
            ASDF_LOG_WARN,
            "logic error: there should be a YAML tree in the file at "
            "this point but it was not found (tree.has_tree = %d; tree.buf = 0x%zu)",
            parser->tree.has_tree,
            parser->tree.buf);
        return NULL;
    }

    size_t size = parser->tree.size;
    const char *buf = (const char *)parser->tree.buf;
    file->tree = fy_document_build_from_string(NULL, buf, size);
    return file->tree;
}


const char *asdf_file_tag_normalize(asdf_file_t *file, const char *tag) {
    assert(file);
    assert(tag);
    asdf_str_map_t *tag_map = &file->tag_map;
    if (asdf_str_map_contains(tag_map, tag))
        return cstr_str(asdf_str_map_at(tag_map, tag));

    char *normalized_tag = asdf_yaml_tag_normalize(tag, file->config->emitter.tag_handles);

    if (!normalized_tag)
        return NULL;

    asdf_str_map_res_t res = asdf_str_map_emplace(tag_map, tag, normalized_tag);
    free(normalized_tag);
    return cstr_str(&res.ref->second);
}


asdf_value_t *asdf_get_value(asdf_file_t *file, const char *path) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (UNLIKELY(!tree))
        return NULL;

    struct fy_node *root = fy_document_root(tree);

    if (UNLIKELY(!root))
        return NULL;

    struct fy_node *node = fy_node_by_path(root, path, -1, FYNWF_PTR_DEFAULT);

    if (!node)
        return NULL;

    asdf_value_t *value = asdf_value_create(file, node);

    if (UNLIKELY(!value)) {
        ASDF_ERROR_OOM(file);
        return NULL;
    }

    return value;
}


/* asdf_is_(type), asdf_get_(type) shortcuts */
#define ASDF_IS_TYPE(type) \
    bool asdf_is_##type(asdf_file_t *file, const char *path) { \
        asdf_value_t *value = asdf_get_value(file, path); \
        if (!value) \
            return false; \
        bool ret = asdf_value_is_##type(value); \
        asdf_value_destroy(value); \
        return ret; \
    }


ASDF_IS_TYPE(mapping)
ASDF_IS_TYPE(sequence)
ASDF_IS_TYPE(string)
ASDF_IS_TYPE(scalar)
ASDF_IS_TYPE(bool)
ASDF_IS_TYPE(null)
ASDF_IS_TYPE(int)
ASDF_IS_TYPE(int8)
ASDF_IS_TYPE(int16)
ASDF_IS_TYPE(int32)
ASDF_IS_TYPE(int64)
ASDF_IS_TYPE(uint8)
ASDF_IS_TYPE(uint16)
ASDF_IS_TYPE(uint32)
ASDF_IS_TYPE(uint64)
ASDF_IS_TYPE(float)
ASDF_IS_TYPE(double)
ASDF_IS_TYPE(timestamp)


asdf_value_err_t asdf_get_mapping(asdf_file_t *file, const char *path, asdf_mapping_t **out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    if (value->raw_type != ASDF_VALUE_MAPPING) {
        asdf_value_destroy(value);
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }

    *out = (asdf_mapping_t *)value;
    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_get_sequence(asdf_file_t *file, const char *path, asdf_sequence_t **out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    if (value->raw_type != ASDF_VALUE_SEQUENCE) {
        asdf_value_destroy(value);
        return ASDF_VALUE_ERR_TYPE_MISMATCH;
    }

    *out = (asdf_sequence_t *)value;
    return ASDF_VALUE_OK;
}


asdf_value_err_t asdf_get_string(
    asdf_file_t *file, const char *path, const char **out, size_t *out_len) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_string(value, out, out_len);
    asdf_value_destroy(value);
    return err;
}


asdf_value_err_t asdf_get_string0(asdf_file_t *file, const char *path, const char **out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_string0(value, out);
    asdf_value_destroy(value);
    return err;
}


asdf_value_err_t asdf_get_scalar(
    asdf_file_t *file, const char *path, const char **out, size_t *out_len) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_scalar(value, out, out_len);
    asdf_value_destroy(value);
    return err;
}


asdf_value_err_t asdf_get_scalar0(asdf_file_t *file, const char *path, const char **out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_scalar0(value, out);
    asdf_value_destroy(value);
    return err;
}


#define ASDF_GET_TYPE(type) \
    /* NOLINTNEXTLINE(bugprone-macro-parentheses) */ \
    asdf_value_err_t asdf_get_##type(asdf_file_t *file, const char *path, type *out) { \
        asdf_value_t *value = asdf_get_value(file, path); \
        if (!value) \
            return ASDF_VALUE_ERR_NOT_FOUND; \
        asdf_value_err_t err = asdf_value_as_##type(value, out); \
        asdf_value_destroy(value); \
        return err; \
    }


#define ASDF_GET_INT_TYPE(type) \
    asdf_value_err_t asdf_get_##type(asdf_file_t *file, const char *path, type##_t *out) { \
        asdf_value_t *value = asdf_get_value(file, path); \
        if (!value) \
            return ASDF_VALUE_ERR_NOT_FOUND; \
        asdf_value_err_t err = asdf_value_as_##type(value, out); \
        asdf_value_destroy(value); \
        return err; \
    }


ASDF_GET_TYPE(bool);
ASDF_GET_INT_TYPE(int8);
ASDF_GET_INT_TYPE(int16);
ASDF_GET_INT_TYPE(int32);
ASDF_GET_INT_TYPE(int64);
ASDF_GET_INT_TYPE(uint8);
ASDF_GET_INT_TYPE(uint16);
ASDF_GET_INT_TYPE(uint32);
ASDF_GET_INT_TYPE(uint64);
ASDF_GET_TYPE(float);
ASDF_GET_TYPE(double);


asdf_value_err_t asdf_get_timestamp(asdf_file_t *file, const char *path, asdf_timestamp_t *out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_timestamp(value, out);
    asdf_value_destroy(value);
    return err;
}


bool asdf_is_extension_type(asdf_file_t *file, const char *path, asdf_extension_t *ext) {
    asdf_value_t *value = asdf_get_value(file, path);
    if (!value)
        return false;

    bool ret = asdf_value_is_extension_type(value, ext);
    asdf_value_destroy(value);
    return ret;
}


asdf_value_err_t asdf_get_extension_type(
    asdf_file_t *file, const char *path, asdf_extension_t *ext, void **out) {
    asdf_value_t *value = asdf_get_value(file, path);

    if (!value)
        return ASDF_VALUE_ERR_NOT_FOUND;

    asdf_value_err_t err = asdf_value_as_extension_type(value, ext, out);
    asdf_value_destroy(value);
    return err;
}


asdf_value_err_t asdf_set_extension_type(
    asdf_file_t *file, const char *path, const void *obj, asdf_extension_t *ext) {
    asdf_value_t *value = asdf_value_of_extension_type(file, obj, ext);

    if (!value)
        return ASDF_VALUE_ERR_EMIT_FAILURE;

    return asdf_set_value(file, path, value);
}


/** Setters */
static asdf_value_err_t asdf_set_node(asdf_file_t *file, const char *path, struct fy_node *node) {
    if (file->mode == ASDF_FILE_MODE_READ_ONLY)
        return ASDF_VALUE_ERR_READ_ONLY;

    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    return asdf_node_insert_at(tree, path, node, true);
}


asdf_value_err_t asdf_set_value(asdf_file_t *file, const char *path, asdf_value_t *value) {
    struct fy_document *tree = asdf_file_tree_document(file);
    asdf_value_err_t err = ASDF_VALUE_ERR_OOM;

    if (!tree)
        goto cleanup;

    struct fy_node *node = value ? asdf_value_normalize_node(value) : NULL;
    err = asdf_set_node(file, path, node);
cleanup:
    value->node = NULL;
    asdf_value_destroy(value);
    return err;
}


// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
asdf_value_err_t asdf_set_string(asdf_file_t *file, const char *path, const char *str, size_t len) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *node = asdf_node_of_string(tree, str, len);

    if (!node)
        return ASDF_VALUE_ERR_OOM;

    return asdf_set_node(file, path, node);
}


// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
asdf_value_err_t asdf_set_string0(asdf_file_t *file, const char *path, const char *str) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *node = asdf_node_of_string0(tree, str);

    if (!node)
        return ASDF_VALUE_ERR_OOM;

    return asdf_set_node(file, path, node);
}


asdf_value_err_t asdf_set_null(asdf_file_t *file, const char *path) {
    struct fy_document *tree = asdf_file_tree_document(file);

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    struct fy_node *node = asdf_node_of_null(tree);

    if (!node)
        return ASDF_VALUE_ERR_OOM;

    return asdf_set_node(file, path, node);
}


#define ASDF_SET_TYPE(typename, type) \
    asdf_value_err_t asdf_set_##typename(asdf_file_t * file, const char *path, type value) { \
        struct fy_document *tree = asdf_file_tree_document(file); \
        if (!tree) \
            return ASDF_VALUE_ERR_OOM; \
        struct fy_node *node = asdf_node_of_##typename(tree, value); \
        if (!node) \
            return ASDF_VALUE_ERR_OOM; \
        return asdf_set_node(file, path, node); \
    }


ASDF_SET_TYPE(bool, bool);
ASDF_SET_TYPE(int8, int8_t);
ASDF_SET_TYPE(int16, int16_t);
ASDF_SET_TYPE(int32, int32_t);
ASDF_SET_TYPE(int64, int64_t);
ASDF_SET_TYPE(uint8, uint8_t);
ASDF_SET_TYPE(uint16, uint16_t);
ASDF_SET_TYPE(uint32, uint32_t);
ASDF_SET_TYPE(uint64, uint64_t);
ASDF_SET_TYPE(float, float);
ASDF_SET_TYPE(double, double);


asdf_value_err_t asdf_set_timestamp(
    asdf_file_t *file, const char *path, const asdf_timestamp_t *timestamp) {
    struct fy_document *tree = asdf_file_tree_document(file);
    struct fy_node *node = NULL;

    if (!tree)
        return ASDF_VALUE_ERR_OOM;

    asdf_value_err_t err = asdf_node_of_timestamp(tree, timestamp, &node);

    if (err != ASDF_VALUE_OK)
        return err;

    return asdf_set_node(file, path, node);
}


asdf_value_err_t asdf_set_mapping(asdf_file_t *file, const char *path, asdf_mapping_t *mapping) {
    struct fy_document *tree = asdf_file_tree_document(file);
    asdf_value_err_t err = ASDF_VALUE_ERR_OOM;

    if (!tree)
        goto cleanup;

    err = asdf_set_node(file, path, asdf_value_normalize_node(&mapping->value));
cleanup:
    /* asdf_set_node implicitly frees the original node, so here set it
     * to null to avoid double-freeing it and then just destroy the asdf_value_t */
    mapping->value.node = NULL;
    asdf_mapping_destroy(mapping);
    return err;
}


asdf_value_err_t asdf_set_sequence(asdf_file_t *file, const char *path, asdf_sequence_t *sequence) {
    struct fy_document *tree = asdf_file_tree_document(file);
    asdf_value_err_t err = ASDF_VALUE_ERR_OOM;

    if (!tree)
        goto cleanup;

    err = asdf_set_node(file, path, asdf_value_normalize_node(&sequence->value));
cleanup:
    /* asdf_set_node implicitly frees the original node, so here set it
     * to null to avoid double-freeing it and then just destroy the asdf_value_t */
    sequence->value.node = NULL;
    asdf_sequence_destroy(sequence);
    return err;
}


asdf_value_t *asdf_file_find(asdf_file_t *file, asdf_value_pred_t pred) {
    return asdf_file_find_ex(file, pred, false, NULL, -1);
}


asdf_value_t *asdf_file_find_ex(
    asdf_file_t *file,
    asdf_value_pred_t pred,
    bool depth_first,
    asdf_value_pred_t descend_pred,
    asdf_depth_t max_depth) {
    asdf_value_t *root = asdf_get_value(file, "");

    if (UNLIKELY(!root))
        return NULL;

    asdf_value_t *found = asdf_value_find_ex(root, pred, depth_first, descend_pred, max_depth);
    asdf_value_destroy(root);
    return found;
}


/** History entry methods */


const asdf_timestamp_t ASDF_TIMESTAMP_NOW__ = {0};


int asdf_history_entry_add_ex(
    asdf_file_t *file,
    const char *description,
    const asdf_timestamp_t *time,
    const asdf_software_t *software) {
    asdf_history_entry_t *entry = calloc(1, sizeof(asdf_history_entry_t));

    if (!entry) {
        ASDF_ERROR_OOM(file);
        goto failure;
    }

    entry->description = strdup(description);

    if (!entry->description) {
        ASDF_ERROR_OOM(file);
        goto failure;
    }

    if (time) {
        asdf_timestamp_t *entry_time = malloc(sizeof(asdf_timestamp_t));

        if (!entry_time) {
            ASDF_ERROR_OOM(file);
            goto failure;
        }

        entry->time = entry_time;

        if (time != ASDF_TIMESTAMP_NOW) {
            *entry_time = *time;
        } else if (asdf_timestamp_now(entry_time) != 0) {
            ASDF_ERROR_SYSTEM(file, errno);
            goto failure;
        }
    }

    if (software) {
        entry->software = (const asdf_software_t **)calloc(2, sizeof(asdf_software_t *));

        if (!entry->software)
            goto failure;

        entry->software[0] = asdf_software_copy(file, software);

        if (!entry->software[0]) {
            ASDF_ERROR_OOM(file);
            goto failure;
        }
    }

    // Just use asdf_array_concat to allocate/extend file->history_entries
    // In practice it will be rare to add more than one entry per opening of
    // the file (existing entries are prepended to this list when outputting)
    asdf_history_entry_t *new_entries[] = {entry, NULL};
    asdf_history_entry_t **entries = (asdf_history_entry_t **)asdf_array_concat(
        (void **)file->history_entries, (const void **)new_entries);

    if (!entries) {
        ASDF_ERROR_OOM(file);
        goto failure;
    }

    file->history_entries = entries;
    return 0;
failure:
    asdf_history_entry_destroy(entry);
    return -1;
}


int asdf_history_entry_add(asdf_file_t *file, const char *description) {
    // Respect the asdf_library override, if any (see asdf_library_set)
    const asdf_software_t *software = file->asdf_library ? file->asdf_library : &libasdf_software;
    return asdf_history_entry_add_ex(file, description, ASDF_TIMESTAMP_NOW, software);
}
