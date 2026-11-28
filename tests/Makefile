CFLAGS ?= -O2

.PHONY: test clean
test: build/session_history_test build/session_journal_test build/vita_plugin_test build/activity_stats_test
	./build/session_history_test
	./build/session_journal_test
	./build/vita_plugin_test
	./build/activity_stats_test

build/activity_stats_test: activity_stats_test.c ../src/activity_stats.c ../src/activity_stats.h ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Werror -pedantic \
	    -I../src $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

build/session_history_test: session_history_test.c ../src/session_history.c ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Werror -pedantic \
	    -I../src $(LDFLAGS) -o $@ session_history_test.c ../src/session_history.c $(LDLIBS)

build/session_journal_test: session_journal_test.c ../src/session_journal.c ../src/session_journal.h ../src/session_history.c ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Werror -pedantic \
	    -I../src $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

build/vita_plugin.o: ../src/main.c ../src/session_history.h ../src/session_journal.h vita_stubs.h
	mkdir -p build/sdk/psp2kern/kernel build/sdk/psp2
	for header in taihen.h psp2/rtc.h psp2kern/kernel/sysmem.h psp2kern/kernel/threadmgr.h psp2kern/kernel/modulemgr.h psp2kern/kernel/iofilemgr.h; do touch build/sdk/$$header; done
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=gnu99 -Wall -Wextra -Werror -include vita_stubs.h \
	    -Ibuild/sdk -D_start=btp_test_start -c $< -o $@

build/vita_plugin_test: vita_plugin_test.c vita_stubs.h build/vita_plugin.o ../src/session_history.c ../src/session_journal.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Werror -pedantic \
	    -I../src $(LDFLAGS) -o $@ $(filter %.c %.o,$^) $(LDLIBS)

clean:
	rm -f build/session_history_test build/session_journal_test build/vita_plugin.o build/vita_plugin_test build/activity_stats_test
