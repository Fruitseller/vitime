#include "session_journal.h"

#include <string.h>

/* Wire offsets are independent of the layout of btp_play_interval. */
enum {
    VERSION = 4,
    FLAGS = 5,
    TITLE = 6,
    TITLE_BYTES = 32,
    START = TITLE + TITLE_BYTES,
    DURATION = START + 8,
    CHECKSUM = DURATION + 8,
    V1 = 1,
    LAUNCH_FLAG = 1
};

static const uint8_t magic[] = {0x42, 0x54, 0x50, 0x4a}; /* BTPJ */

static void write_le(uint8_t *bytes, size_t count, uint64_t value)
{
    for (size_t i = 0; i < count; ++i) {
        bytes[i] = (uint8_t)value;
        value >>= 8;
    }
}

static uint64_t read_le(const uint8_t *bytes, size_t count)
{
    uint64_t value = 0;
    while (count > 0)
        value = (value << 8) | bytes[--count];
    return value;
}

static uint32_t record_crc(const uint8_t *bytes)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < CHECKSUM; ++i) {
        crc ^= bytes[i];
        for (unsigned int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return crc ^ UINT32_MAX;
}

bool btp_journal_encode(const btp_play_interval *interval, uint8_t *buffer,
    size_t capacity)
{
    if (!interval || !buffer || capacity < BTP_JOURNAL_RECORD_SIZE)
        return false;

    const char *end = memchr(interval->title_id, '\0', sizeof(interval->title_id));
    if (!end || end == interval->title_id ||
        interval->duration_us > UINT64_MAX - interval->start_unix_us)
        return false;
    size_t title_length = (size_t)(end - interval->title_id);
    if (title_length >= TITLE_BYTES)
        return false;

    memcpy(buffer, magic, sizeof(magic));
    buffer[VERSION] = V1;
    buffer[FLAGS] = interval->started_by_launch ? LAUNCH_FLAG : 0;
    memset(buffer + TITLE, 0, TITLE_BYTES);
    memcpy(buffer + TITLE, interval->title_id, title_length);
    write_le(buffer + START, 8, interval->start_unix_us);
    write_le(buffer + DURATION, 8, interval->duration_us);
    write_le(buffer + CHECKSUM, 4, record_crc(buffer));
    return true;
}

btp_journal_result btp_journal_decode(const uint8_t *buffer, size_t length,
    btp_play_interval *interval)
{
    if (!buffer || !interval)
        return BTP_JOURNAL_INVALID_ARGUMENT;
    if (length <= VERSION)
        return BTP_JOURNAL_TRUNCATED;
    if (memcmp(buffer, magic, sizeof(magic)) != 0)
        return BTP_JOURNAL_CORRUPT;
    if (buffer[VERSION] != V1)
        return BTP_JOURNAL_UNSUPPORTED_VERSION;
    if (length < BTP_JOURNAL_RECORD_SIZE)
        return BTP_JOURNAL_TRUNCATED;
    if (read_le(buffer + CHECKSUM, 4) != record_crc(buffer) ||
        buffer[FLAGS] > LAUNCH_FLAG)
        return BTP_JOURNAL_CORRUPT;

    btp_play_interval decoded = {0};
    const uint8_t *title = buffer + TITLE;
    const uint8_t *end = memchr(title, 0, TITLE_BYTES);
    if (!end || end == title)
        return BTP_JOURNAL_CORRUPT;
    size_t title_length = (size_t)(end - title);
    if (title_length >= sizeof(decoded.title_id))
        return BTP_JOURNAL_CORRUPT;
    for (size_t i = title_length + 1; i < TITLE_BYTES; ++i) {
        if (title[i] != 0)
            return BTP_JOURNAL_CORRUPT;
    }

    decoded.start_unix_us = read_le(buffer + START, 8);
    decoded.duration_us = read_le(buffer + DURATION, 8);
    if (decoded.duration_us > UINT64_MAX - decoded.start_unix_us)
        return BTP_JOURNAL_CORRUPT;
    memcpy(decoded.title_id, title, title_length);
    decoded.started_by_launch = buffer[FLAGS] == LAUNCH_FLAG;
    *interval = decoded;
    return BTP_JOURNAL_OK;
}
