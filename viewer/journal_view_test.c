#include "journal_view.h"
#include "session_journal.h"

#include <assert.h>
#include <string.h>

static void append(FILE *file, btp_play_interval interval)
{
    uint8_t bytes[BTP_JOURNAL_RECORD_SIZE];
    assert(btp_journal_encode(&interval, bytes, sizeof(bytes)));
    assert(fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes));
}

int main(void)
{
    btp_journal_view view = {0};
    FILE *file = tmpfile();
    assert(file);
    btp_view_read(&view, file);
    assert(view.status == BTP_VIEW_READY && view.count == 0);
    rewind(file);
    append(file, (btp_play_interval){"VITA00001", 300, 40, true});
    append(file, (btp_play_interval){"PSP000001", 250, 80, true});
    append(file, (btp_play_interval){"VITA00001", 100, 20, false});
    assert(fwrite("BT", 1, 2, file) == 2);
    rewind(file);
    btp_view_read(&view, file);
    assert(view.status == BTP_VIEW_SHORT_TAIL && view.records == 3 && view.count == 2);
    btp_view_sort(&view, false);
    assert(!strcmp(view.titles[0].title_id, "PSP000001"));
    const btp_view_title *vita = &view.titles[1];
    assert(!strcmp(vita->title_id, "VITA00001") && vita->playtime_us == 60);
    assert(vita->launches == 1 && vita->intervals == 2);
    assert(vita->first_us == 100 && vita->last_us == 340);
    assert(vita->recent[0].start_unix_us == 100 && vita->recent[1].start_unix_us == 300);
    fclose(file);

    file = tmpfile();
    assert(file);
    assert(fwrite("BTPJ\2", 1, 5, file) == 5);
    rewind(file);
    btp_view_read(&view, file);
    assert(view.status == BTP_VIEW_NEW_VERSION && view.count == 0);
    fclose(file);

    file = tmpfile();
    assert(file);
    append(file, (btp_play_interval){"VITA00001", 100, 20, true});
    assert(fseek(file, 46, SEEK_SET) == 0 && fputc(0, file) == 0);
    assert(fseek(file, 0, SEEK_END) == 0);
    append(file, (btp_play_interval){"PSP000001", 250, 80, true});
    rewind(file);
    btp_view_read(&view, file);
    assert(view.status == BTP_VIEW_BAD_RECORD && view.count == 0);
    fclose(file);
    btp_view_clear(&view);
    return 0;
}
