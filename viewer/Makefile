CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c99

.PHONY: test
test: build/calendar_test build/journal_view_test build/legacy_view_test
	./build/calendar_test
	./build/journal_view_test
	./build/legacy_view_test

build/calendar_test: calendar_test.c calendar.c calendar.h ../src/activity_stats.h ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I../src $(filter %.c,$^) -o $@

build/journal_view_test: journal_view_test.c journal_view.c journal_view.h calendar.c calendar.h ../src/activity_stats.c ../src/activity_stats.h ../src/session_journal.c ../src/session_journal.h ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I../src $(filter %.c,$^) -o $@

build/legacy_view_test: legacy_view_test.c legacy_view.c legacy_view.h ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I../src $(filter %.c,$^) -o $@
