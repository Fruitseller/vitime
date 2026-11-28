#ifndef BETTERTRACKPLUG_LEGACY_VIEW_H
#define BETTERTRACKPLUG_LEGACY_VIEW_H

#include "session_history.h"
#include <stddef.h>

#define BTP_VIEW_RECORDS_PATH "ux0:/data/TrackPlug/Records"

typedef struct {
    char title_id[BTP_TITLE_ID_CAPACITY];
    uint64_t seconds;
} btp_legacy_title;

typedef enum {
    BTP_LEGACY_READY,
    BTP_LEGACY_MISSING,
    BTP_LEGACY_IO_ERROR,
    BTP_LEGACY_NO_MEMORY
} btp_legacy_status;

typedef struct {
    btp_legacy_title *titles;
    size_t count, skipped;
    btp_legacy_status status;
} btp_legacy_view;

/* Initialize with {0}. Read replaces the snapshot and keeps any usable rows
 * on error. Only regular files with a valid title ID and .bin suffix qualify.
 * The skipped count covers candidate files that could not be decoded. */
void btp_legacy_read(btp_legacy_view *view, const char *directory);
void btp_legacy_view_clear(btp_legacy_view *view);
/* Largest total first unless by_id is set. Title ID breaks ties. */
void btp_legacy_sort(btp_legacy_view *view, bool by_id);

#endif
