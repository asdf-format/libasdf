/**
 * Umbrella header for all ``core/`` extensions
 *
 * Effectively, including this header is a shortcut for including
 * ``<asdf/core/asdf.h>``,
 * :doc:`asdf/core/ndarray.h </api/asdf/core/ndarray.h>` and so in, including
 * any future headers under ``asdf/core/``.
 */

#ifndef ASDF_CORE_H
#define ASDF_CORE_H

#include <asdf/core/asdf.h>               // IWYU pragma: export
#include <asdf/core/datatype.h>           // IWYU pragma: export
#include <asdf/core/extension_metadata.h> // IWYU pragma: export
#include <asdf/core/history_entry.h>      // IWYU pragma: export
#include <asdf/core/ndarray.h>            // IWYU pragma: export
#include <asdf/core/software.h>           // IWYU pragma: export

#endif /* ASDF_CORE_H */
