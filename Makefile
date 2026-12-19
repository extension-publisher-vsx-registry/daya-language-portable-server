CC ?= cc
CFLAGS ?= -O3 -Wall -Wextra
LIBS = -lpthread -lm

all: daya

daya: src/daya_posix.c
	$(CC) $(CFLAGS) src/daya_posix.c -o daya $(LIBS)

clean:
	rm -f daya
