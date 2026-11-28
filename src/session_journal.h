#ifndef BETTERTRACKPLUG_SESSION_JOURNAL_H
#define BETTERTRACKPLUG_SESSION_JOURNAL_H

#include <stddef.h>

#include "session_history.h"

#define BTP_JOURNAL_RECORD_SIZE 58

typedef enum {
    BTP_JOURNAL_OK,
    BTP_JOURNAL_TRUNCATED,
    BTP_JOURNAL_CORRUPT,
    BTP_JOURNAL_UNSUPPORTED_VERSION,
    BTP_JOURNAL_INVALID_ARGUMENT
} btp_journal_result;

/*
 * Encode one completed play interval. Return false on null pointers, short
 * capacity, an empty or unterminated title ID, or Unix end overflow. On failure,
 * leave the buffer unchanged. On success, write exactly BTP_JOURNAL_RECORD_SIZE
 * bytes. Input and output must not overlap.
 */
bool btp_journal_encode(const btp_play_interval *interval, uint8_t *buffer,
    size_t capacity);

/*
 * Decode the first record in the buffer, ignoring any bytes after it. Only OK
 * writes to interval. Non-null buffer and interval pointers are required and
 * must not overlap. Fewer than five bytes are truncated; once the magic and
 * version are available, bad magic is corrupt and unknown versions are
 * unsupported. A short V1 record is truncated; invalid full V1 records are
 * corrupt. Advance by BTP_JOURNAL_RECORD_SIZE only after success.
 */
btp_journal_result btp_journal_decode(const uint8_t *buffer, size_t length,
    btp_play_interval *interval);

#endif
