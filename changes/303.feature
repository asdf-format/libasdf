Added `asdf_history_entry_add_ex`, an extended version of
`asdf_history_entry_add` which allows setting the ``time`` and ``software``
properties of the new history entry, or omitting either of them by passing
``NULL``.  Pass ``ASDF_TIMESTAMP_NOW`` to use the current system time.

Both functions are now declared in ``asdf/file.h``.
