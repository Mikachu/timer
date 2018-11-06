CC=gcc
SPARSE=sparse

all:
	$(CC) -std=c99 timer.c `pkg-config gtk+-2.0 --cflags --libs` `pkg-config x11 --cflags --libs` -o timer $(CFLAGS)

clean:
	rm -f timer

check:
	$(SPARSE) `pkg-config gtk+-2.0 --cflags` timer.c $(WFLAGS)
