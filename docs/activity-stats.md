# Activity log statistics

The native viewer can compile [`src/activity_stats.c`](../src/activity_stats.c)
and feed the decoded records from the [session journal](session-journal.md)
to `btp_activity_stats_add`. The accumulator retains one row per title, not
one row per interval. The viewer owns file I/O and decides how to display a
partial or unreadable journal. Dispose of each accumulator when finished.

Set `.range = {from, to}` in Unix microseconds. Convert local day, week, month,
or year boundaries to Unix timestamps before passing them in. For example,
use the next local midnight rather than adding 24 hours to the current one;
days can be shorter or longer when the clock changes.

Playtime is the overlap with `[from, to)`. A launch belongs only to the range
containing its start; a resume never counts as a launch. A zero-duration
interval belongs to the range containing its timestamp. First played is the
earliest clipped start, and last played is the latest clipped end. Check
`has_play` before using those dates; the Unix epoch is a valid timestamp.
`btp_activity_average` divides in-range playtime by in-range launches. It can
include play from earlier launches and returns no value when there are no
launches in the range. It is not an average of complete sessions.

Call `btp_activity_stats_sort` for per-title rankings. It breaks ties by title
ID and sorts titles with no average after those with a defined average.

Display existing `Records/*.bin` totals separately as undated lifetime data.
Those files may already include playtime also present in the journal. Do not
add the two figures or use the legacy files to infer launches or dates.

Run `make -C tests test` to exercise the statistics with a host C99 compiler.
