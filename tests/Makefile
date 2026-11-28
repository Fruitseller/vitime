CFLAGS ?= -O2

.PHONY: test clean
test: build/session_history_test
	./build/session_history_test

build/session_history_test: session_history_test.c ../src/session_history.c ../src/session_history.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -Wall -Wextra -Werror -pedantic \
	    -I../src $(LDFLAGS) -o $@ session_history_test.c ../src/session_history.c $(LDLIBS)

clean:
	rm -f build/session_history_test
