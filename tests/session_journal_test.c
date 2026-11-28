#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "session_journal.h"

/* V1 fixture with a CRC computed independently using zlib. */
static const uint8_t v1_record[] = {
    0x42, 0x54, 0x50, 0x4a, 1, 1,
    0x50, 0x43, 0x53, 0x45, 0x30, 0x30, 0x30, 0x30, 0x31,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
    0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11,
    0x38, 0x83, 0xd4, 0x7f
};

static void v1_record_round_trips_with_stable_bytes(void)
{
    const btp_play_interval interval = {
        "PCSE00001", UINT64_C(0x0102030405060708),
        UINT64_C(0x1112131415161718), true
    };
    uint8_t encoded[BTP_JOURNAL_RECORD_SIZE];
    btp_play_interval decoded = {0};

    assert(btp_journal_encode(&interval, encoded, sizeof(encoded)));
    assert(sizeof(encoded) == sizeof(v1_record));
    assert(memcmp(encoded, v1_record, sizeof(encoded)) == 0);

    assert(btp_journal_decode(v1_record, sizeof(v1_record), &decoded) == BTP_JOURNAL_OK);
    assert(strcmp(decoded.title_id, "PCSE00001") == 0);
    assert(decoded.start_unix_us == UINT64_C(0x0102030405060708));
    assert(decoded.duration_us == UINT64_C(0x1112131415161718));
    assert(decoded.started_by_launch);
}

static void session_intervals_round_trip_in_journal_order(void)
{
    const char *title = "1234567890123456789012345678901";
    const uint64_t launch_us = UINT64_C(1704067199500000);
    btp_session_history history = {0};
    btp_play_interval interval;
    uint8_t journal[2 * BTP_JOURNAL_RECORD_SIZE];
    uint8_t *second = journal + BTP_JOURNAL_RECORD_SIZE;

    assert(btp_session_apply(&history, BTP_LAUNCH, title,
        (btp_session_time){10, launch_us}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_SUSPEND, title,
        (btp_session_time){1500010, 0}, &interval) == BTP_HISTORY_INTERVAL);
    assert(btp_journal_encode(&interval, journal, sizeof(journal)));
    assert(btp_session_apply(&history, BTP_RESUME, title,
        (btp_session_time){5000000, UINT64_MAX}, &interval) == BTP_HISTORY_UPDATED);
    assert(btp_session_apply(&history, BTP_EXIT, title,
        (btp_session_time){5000000, 0}, &interval) == BTP_HISTORY_INTERVAL);
    assert(btp_journal_encode(&interval, second, BTP_JOURNAL_RECORD_SIZE));

    assert(btp_journal_decode(journal, sizeof(journal), &interval) == BTP_JOURNAL_OK);
    assert(strcmp(interval.title_id, title) == 0);
    assert(interval.start_unix_us == launch_us);
    assert(interval.duration_us == 1500000);
    assert(interval.started_by_launch);
    assert(btp_journal_decode(second, BTP_JOURNAL_RECORD_SIZE, &interval) == BTP_JOURNAL_OK);
    assert(strcmp(interval.title_id, title) == 0);
    assert(interval.start_unix_us == UINT64_MAX);
    assert(interval.duration_us == 0);
    assert(!interval.started_by_launch);
}

static void assert_decode_rejected(const uint8_t *bytes, size_t length,
    btp_journal_result expected)
{
    const btp_play_interval previous = {"previous", 99, 77, true};
    btp_play_interval output = previous;

    assert(btp_journal_decode(bytes, length, &output) == expected);
    assert(memcmp(output.title_id, previous.title_id, sizeof(output.title_id)) == 0);
    assert(output.start_unix_us == previous.start_unix_us);
    assert(output.duration_us == previous.duration_us);
    assert(output.started_by_launch == previous.started_by_launch);
}

static void incomplete_records_and_bad_headers_are_distinguished(void)
{
    uint8_t bytes[sizeof(v1_record)];

    for (size_t length = 0; length < sizeof(bytes); ++length)
        assert_decode_rejected(v1_record, length, BTP_JOURNAL_TRUNCATED);
    memcpy(bytes, v1_record, sizeof(bytes));
    bytes[4] = 2;
    assert_decode_rejected(bytes, 5, BTP_JOURNAL_UNSUPPORTED_VERSION);
    bytes[0] ^= 1;
    assert_decode_rejected(bytes, sizeof(bytes), BTP_JOURNAL_CORRUPT);
    assert_decode_rejected(NULL, sizeof(bytes), BTP_JOURNAL_INVALID_ARGUMENT);
    assert(btp_journal_decode(v1_record, sizeof(v1_record), NULL) == BTP_JOURNAL_INVALID_ARGUMENT);
}

static void checksum_catches_damaged_data(void)
{
    uint8_t bytes[sizeof(v1_record)];
    memcpy(bytes, v1_record, sizeof(bytes));
    bytes[38] ^= 1;
    assert_decode_rejected(bytes, sizeof(bytes), BTP_JOURNAL_CORRUPT);
}

static void well_checksummed_records_still_need_valid_fields(void)
{
    /* CRCs for each edited fixture were computed independently using zlib. */
    static const struct {
        size_t offset;
        size_t count;
        uint8_t value;
        uint8_t crc[4];
    } cases[] = {
        {5, 1, 2, {0x4c, 0xf4, 0x4d, 0x35}},     /* Unknown flag. */
        {6, 9, 0, {0x3c, 0x08, 0x75, 0xc3}},     /* Empty title ID. */
        {6, 32, 0x41, {0xe9, 0x15, 0xb4, 0x6f}}, /* Unterminated title ID. */
        {16, 1, 0x58, {0xb4, 0x4d, 0x5f, 0xc6}}, /* Nonzero title padding. */
        {38, 8, 0xff, {0xf2, 0xff, 0x2f, 0x6c}}  /* Unix end overflow. */
    };
    uint8_t bytes[sizeof(v1_record)];

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        memcpy(bytes, v1_record, sizeof(bytes));
        memset(bytes + cases[i].offset, cases[i].value, cases[i].count);
        memcpy(bytes + 54, cases[i].crc, sizeof(cases[i].crc));
        assert_decode_rejected(bytes, sizeof(bytes), BTP_JOURNAL_CORRUPT);
    }
}

static void encoder_rejects_invalid_input_without_writing(void)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    uint8_t untouched[sizeof(bytes)];
    btp_play_interval interval = {"PCSE00001", 0, 1, true};
    memset(bytes, 0xa5, sizeof(bytes));
    memset(untouched, 0xa5, sizeof(untouched));

    assert(!btp_journal_encode(&interval, bytes, sizeof(bytes) - 1));
    assert(!btp_journal_encode(NULL, bytes, sizeof(bytes)));
    assert(!btp_journal_encode(&interval, NULL, sizeof(bytes)));
    interval.start_unix_us = UINT64_MAX;
    assert(!btp_journal_encode(&interval, bytes, sizeof(bytes)));
    interval.start_unix_us = 0;
    interval.title_id[0] = '\0';
    assert(!btp_journal_encode(&interval, bytes, sizeof(bytes)));
    memset(interval.title_id, 'X', sizeof(interval.title_id));
    assert(!btp_journal_encode(&interval, bytes, sizeof(bytes)));
    assert(memcmp(bytes, untouched, sizeof(bytes)) == 0);
}

int main(void)
{
    v1_record_round_trips_with_stable_bytes();
    session_intervals_round_trip_in_journal_order();
    incomplete_records_and_bad_headers_are_distinguished();
    checksum_catches_damaged_data();
    well_checksummed_records_still_need_valid_fields();
    encoder_rejects_invalid_input_without_writing();
    puts("session journal tests passed");
    return 0;
}
