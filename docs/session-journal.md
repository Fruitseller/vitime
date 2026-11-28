# Session journal format

The journal is a sequence of completed play intervals in recording order, with
no file-level header. Store only intervals that the model emits. A launch or
resume by itself does not produce a record. Existing lifetime totals are not
journal records and have no dates to import into the journal.

## Version 1

Each record is 58 bytes. Integers wider than one byte are unsigned and
little-endian. The format does not depend on C struct layout or alignment.

| Byte offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | Magic bytes `42 54 50 4a` (ASCII `BTPJ`) |
| 4 | 1 | Version, `1` |
| 5 | 1 | `1` for an interval started by launch, `0` for one started by resume |
| 6 | 32 | Title ID, 1 to 31 nonzero bytes followed by zero padding |
| 38 | 8 | Start time in microseconds since the Unix epoch |
| 46 | 8 | Play duration in microseconds, measured by the monotonic clock |
| 54 | 4 | CRC-32/ISO-HDLC of bytes 0 through 53, as used by zlib `crc32` |

Zero duration is valid. Start plus duration must fit in an unsigned 64-bit
integer. The checksum detects accidental damage, not tampering.

## Reading records

The [codec](../src/session_journal.h) works on caller-provided buffers and does
not allocate or perform file I/O. Advance by one record only after a successful
decode. A partial final V1 record is reported as truncated, so callers can keep
the complete records before it. Do not scan forward after corruption or assume
an unsupported version is the same size as V1. An unrecognized version is
reported as unsupported before validating the rest of that record.
