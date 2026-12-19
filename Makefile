CC ?= cc
CFLAGS ?= -O2 -Wall -Wno-implicit-int -Wno-unused-variable -Wno-unused-but-set-variable -Wno-pointer-sign -Wno-old-style-definition -Wno-endif-labels -Wno-parentheses -Wno-return-type -Wno-incompatible-pointer-types -Wno-missing-braces
CPPFLAGS += -DSHAPE
LDLIBS += -lX11 -lXext -lXrandr -lm
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man/man6

.PHONY: all clean install

all: oneko

oneko: oneko.c oneko.h patchlevel.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ oneko.c $(LDFLAGS) $(LDLIBS)

install: oneko
	install -Dm755 oneko $(DESTDIR)$(BINDIR)/oneko
	install -Dm644 oneko.man $(DESTDIR)$(MANDIR)/oneko.6

clean:
	rm -f oneko *.o
