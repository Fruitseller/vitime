CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c99

.PHONY: test
test: build/journal_view_test
	./build/journal_view_test

build/journal_view_test: journal_view_test.c journal_view.c journal_view.h ../src/session_journal.c ../src/session_journal.h ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -I../src journal_view_test.c journal_view.c ../src/session_journal.c -o $@
