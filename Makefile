CC=gcc
SPARSE=sparse

all:
	$(CC) -std=c99 `pkg-config gtk+-2.0 --cflags --libs` `pkg-config x11 --cflags --libs` timer.c -o timer $(CFLAGS)

clean:
	rm -f timer

check:
	$(SPARSE) `pkg-config gtk+-2.0 --cflags` timer.c $(WFLAGS)
