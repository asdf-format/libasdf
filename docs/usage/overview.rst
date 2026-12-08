High-level overview
###################

  What does this library actually *do*?

To answer that, it helps to understand what an ASDF file is.

At its core, an ASDF file is a human-readable **YAML document** with optional
binary data blocks attached. The YAML portion--called the
:ref:`tree <tree-in-depth>`--describes the structure and metadata of the file.
The binary blocks that may follow typically store large numerical arrays,
images, or other data that would be inefficient to represent directly in YAML.

Together, the YAML tree and the binary blocks form a single coherent data model:
the tree provides the structure and metadata, while the blocks hold the raw
data. The tree itself usually follows a particular *schema* that defines the
expected keys, value types, and overall organization.

All data in an ASDF file--whether metadata or large arrays--is accessed through
this tree. Conceptually, you can think of the file as one big nested mapping
structure (like a Python :py:obj:`dict`) containing values of many different
kinds.

The basic building blocks
=========================

A YAML document contains three main types of values:

* Mappings--collection of key/value pairs (aka hash maps, dictionaries, etc.)
* Sequences--ordered collections (aka arrays, lists, etc.)
* Scalars--simple values such as numbers, strings, or booleans

.. note::

  YAML itself does not prescribe strict types for scalar values--it treats them
  effectively as plain strings. However, the `YAML Core Schema`_ defines a
  common set of interpretations (e.g., numbers, booleans, and null), and most
  high-level languages such as Python, JavaScript, etc. that implement YAML
  parsers adhere to this convention.

  libasdf adheres to this schema as well when reading and writing scalars,
  though it is also :c:func:`possible <asdf_get_scalar>` to access values as
  raw scalars.

Beyond the core types: tags
===========================

In addition to these core YAML types, ASDF supports values that represent
complex or domain-specific objects. This is achieved using **YAML tags**, which
associate a value with a particular type definition known to the software.

Tags allow arbitrary objects--such as coordinate systems, physical units, or
n-dimensional arrays--to be serialized and deserialized in a structured way.
For example, a tag might tell libasdf that a particular mapping should be
interpreted as an ``ndarray`` instead of a plain dictionary.

.. code-block:: yaml
  :caption: A mapping tagged as an ndarray

  data: !core/ndarray-1.1.0
     source: 0
     datatype: int64
     byteorder: little
     shape: [1024, 1024]

This mechanism is similar to how YAML-based serializers in Python can store and
restore instances of custom classes.

ASDF was originally designed around a Python reference implementation, and while
the format itself is language-independent, it retains this spirit of structured
object serialization. One of the most common tagged objects is the **ndarray**,
which provides efficient storage for numerical array data--described next.

.. _ndarrays:

ndarrays (N-dimension typed arrays)
===================================

One of the most important and widely used types in ASDF is the **ndarray**.
The concept originates from `NumPy`_, the Python library for efficient
numerical computing with *n*-dimensional arrays.  In the
:external:doc:`Python ASDF implementation <asdf/arrays>`, NumPy arrays are
serialized under the tag
:ref:`core/ndarray <stsci.edu/asdf/core/ndarray-1.1.0>`.
Although the tag name and conventions come from Python, the underlying idea is
language-independent: an ``ndarray`` represents a typed, multi-dimensional
array of (typically) numerical values.

When an ``ndarray`` is stored in an ASDF file, the actual numeric data is not
written directly into the YAML document.  Instead, it is stored in a separate
**binary block**, and the ``ndarray`` node in the YAML tree contains only the
metadata needed to interpret that block.  This metadata includes information such
as the array's shape, data type, byte order, and the reference (or "source") of
the binary data.

From the point of view of the ASDF file format, a binary block is just a
contiguous sequence of bytes with no intrinsic meaning or structure.  It is
the corresponding ``ndarray`` metadata in the tree that gives those bytes their
shape and semantic content--turning them into a structured numerical array.

This separation between structure (in YAML) and data (in binary blocks) is one
of the key design principles of ASDF.  It allows the format to combine human
readability and flexibility in metadata with efficient storage and access for
large numerical datasets.

To summarize
============

So to come back to the question at the top of this page: What does libasdf
*do*?  It simply reads values of different types from, and writes them to,
the tree structure of an ASDF file.

In addition to standard mapping, sequence, and scalar types it also supports
the core ASDF data types as well as custom data types through an extension
mechanism allowing them to be read into (and written from) C-native
datastructures like
`asdf_ndarray_t`.  Additionally it includes a few convenience functions for
working with standard data types, such as for reading ndarray data by
:c:func:`tiles <asdf_ndarray_read_tile_ndim>`, with more to be added as common
use cases are discovered.


.. _implementation-status:

Implementation status
=====================

libasdf implements version 1.6.0 of the :ref:`ASDF specification and core
schemas <asdf-standard:asdf-standard>`, the version recorded in a file's
``#ASDF_STANDARD`` header line, and it passes tests reading reference files
written against earlier versions.  It can read and write the YAML tree and
binary blocks (including the block index, block checksums, and ``zlib``,
``bzp2``, and ``lz4`` compression), and has built-in support for the
``core/asdf``, ``core/software``, ``core/history_entry``,
``core/extension_metadata``, and ``core/ndarray`` core schemas, as well as the
``time`` schema.  This is enough to read most ASDF files one is likely to
encounter, but some features are not yet implemented.  They are listed below,
with links to the GitHub issues tracking them where one exists.

The specification
-----------------

* **Streamed blocks**: an array stored in a streamed block (``source: -1``,
  with ``'*'`` as the first dimension of its shape) cannot be read
  (:issue:`226`).
* **External arrays**: an array whose ``source`` is the URI of another ASDF
  file (an "exploded" file) cannot be read (:issue:`225`).
* **References**: JSON Pointer references (``$ref``) to other parts of the
  tree or to other files are not resolved.  This is by design: removing them
  from the specification has been proposed (:standard-issue:`444`), and it is
  `unclear <https://github.com/asdf-format/asdf-standard/issues/261#issuecomment-3117790302>`__
  whether they have ever been used in real data.  Internal references are
  better made with YAML anchors and aliases.  Support may still be added if it
  turns out to be needed for reading older files.
* **YAML anchors and aliases**: aliases are resolved transparently when
  reading, but there is no way to tell that a value was read through an
  alias, nor to create anchors and aliases when writing (:issue:`35`).
* **Schema validation**: trees are not validated against their schemas, on
  either reading or writing.

Core schemas
------------

``core/ndarray`` is supported, with these exceptions.  The following
datatypes are recognized, but libasdf cannot convert their elements to C
types; their data is available only as raw bytes, through
`asdf_ndarray_data`:

* **Complex datatypes**: ``complex64`` and ``complex128`` (:issue:`215`).
* **String datatypes**: ``ascii`` and ``ucs4`` (:issue:`46`).  Inline
  string arrays cannot be read at all.
* **Structured datatypes**: there are no APIs for reading their fields or
  columns (:issue:`47`).

Also, **masks** (``mask``), whether a single mask value or a mask array, are
ignored (:issue:`48`).  See also the :doc:`asdf/core/ndarray.h
</api/asdf/core/ndarray.h>` API documentation for details of what is
supported.

The following core schemas have no built-in support:

* ``core/complex``: complex scalars in the tree (:issue:`216`).
* ``core/constant`` (:issue:`217`).
* ``core/externalarray`` (see external arrays, above).
* ``core/integer``: integers too large for 64 bits.  This is not a priority,
  as the schema is unused in practice and dropping it from the core schemas
  is planned (:standard-issue:`453`), but support may be added if needed.

Other schemas
-------------

The ASDF specification does not require these schemas, but they are
distributed alongside the core schemas and appear in some files:

* ``time``: arrays of times are not supported (:issue:`237`).
* ``unit/unit`` (:issue:`190`), ``unit/quantity``, and ``unit/defunit``.
* ``table/table`` and ``table/column``.
* ``fits/fits``.
* The legacy ``transform`` and ``wcs`` schemas.  For gwcs objects, see the
  separate `libasdf-gwcs <https://github.com/asdf-format/libasdf-gwcs>`__
  extension.
* The YAML ``timestamp`` tag (``tag:yaml.org,2002:timestamp``) (:issue:`77`).

Values with tags that libasdf does not recognize can still be read as generic
mappings, sequences, or scalars, and their tags read with `asdf_value_tag`.
