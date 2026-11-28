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

## Vita writer

The plugin writes `ux0:/data/TrackPlug/sessions.bin`. It takes the UTC start
timestamp from the Vita RTC at launch or resume and measures duration with
the kernel's accumulated system-time counter. If the start timestamp is
unavailable, it updates lifetime playtime without adding an undated record.
The plugin needs to observe a native title's launch to track that process.

For Adrenaline, the existing one-second poll observes game changes and returns
to the XMB. The first observation of a game starts its interval. After a
resume, the next matching observation resumes the game. These times are poll
times, not exact PSP event times. The Adrenaline shell itself is not a title
in the journal.

The writer never truncates the journal. Before appending to an existing file,
it checks the size alignment and decodes the first and last records. This is a
bounded check, not a scan of the interior. If a write leaves a partial record,
later appends stop rather than writing beyond it. Back up the file before
attempting recovery. To resume logging without modifying the damaged file,
move it out of the journal path while the plugin is inactive.
