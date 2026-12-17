Added support for YAML timestamps (``tag:yaml.org,2002:timestamp``).  Plain
scalars such as ``2001-12-14T21:59:43.10-05:00`` or ``2002-12-14``, and
scalars explicitly tagged ``!!timestamp``, now have the new value type
``ASDF_VALUE_TIMESTAMP`` and can be read into an ``asdf_timestamp_t`` with
``asdf_value_as_timestamp`` / ``asdf_get_timestamp``, and written with
``asdf_value_of_timestamp`` / ``asdf_set_timestamp`` and the mapping and
sequence setters.

These are plain ISO8601-style date/time values with UTC offsets and
nanosecond-scale fractional seconds represented, and should not be confused
with the previously existing `asdf_time_t` used for astronomy applications.

This constitutes a slight behavior change: previously an *unquoted* scalar like
``2026-12-15`` would have had type `ASDF_VALUE_STRING`; now it comes back as
type `ASDF_VALUE_TIMESTAMP`.  However, timestamps can still be read as strings
with ``asdf_value_as_string``.

Helpers are provided for converting timestamps to and from ``struct tm`` and
``struct timespec``, and for getting the current time.
