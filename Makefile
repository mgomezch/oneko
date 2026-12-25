CC ?= cc
WAYLAND_SCANNER ?= wayland-scanner
USE_WAYLAND ?= 1

CFLAGS ?= -O2 -Wall -Wno-implicit-int -Wno-unused-variable -Wno-unused-but-set-variable -Wno-pointer-sign -Wno-old-style-definition -Wno-endif-labels -Wno-parentheses -Wno-return-type -Wno-incompatible-pointer-types -Wno-missing-braces
CPPFLAGS += -DSHAPE
LDLIBS += -lX11 -lXext -lXrandr -lm
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man/man6

WAYLAND_PROTOCOLS_DIR ?= $(shell pkg-config --variable=pkgdatadir wayland-protocols 2>/dev/null)
WLR_PROTOCOLS_DIR ?= $(shell pkg-config --variable=pkgdatadir wlr-protocols 2>/dev/null)

PROTO_SRCS =
PROTO_HDRS =
EXTRA_SRCS = mind.c toy.c

ifeq ($(USE_WAYLAND),1)
CPPFLAGS += -DUSE_WAYLAND -I.
LDLIBS += -lwayland-client
PROTO_HDRS += xdg-shell-client-protocol.h \
              xdg-output-unstable-v1-client-protocol.h \
              wlr-layer-shell-unstable-v1-client-protocol.h
PROTO_SRCS += xdg-shell-client-protocol.c \
              xdg-output-unstable-v1-client-protocol.c \
              wlr-layer-shell-unstable-v1-client-protocol.c
EXTRA_SRCS += wayland_backend.c $(PROTO_SRCS)
endif

.PHONY: all clean install

all: oneko

xdg-shell-client-protocol.h:
	$(WAYLAND_SCANNER) client-header $(WAYLAND_PROTOCOLS_DIR)/stable/xdg-shell/xdg-shell.xml $@

xdg-shell-client-protocol.c:
	$(WAYLAND_SCANNER) private-code $(WAYLAND_PROTOCOLS_DIR)/stable/xdg-shell/xdg-shell.xml $@

xdg-output-unstable-v1-client-protocol.h:
	$(WAYLAND_SCANNER) client-header $(WAYLAND_PROTOCOLS_DIR)/unstable/xdg-output/xdg-output-unstable-v1.xml $@

xdg-output-unstable-v1-client-protocol.c:
	$(WAYLAND_SCANNER) private-code $(WAYLAND_PROTOCOLS_DIR)/unstable/xdg-output/xdg-output-unstable-v1.xml $@

wlr-layer-shell-unstable-v1-client-protocol.h: xdg-shell-client-protocol.h
	$(WAYLAND_SCANNER) client-header $(WLR_PROTOCOLS_DIR)/unstable/wlr-layer-shell-unstable-v1.xml $@

wlr-layer-shell-unstable-v1-client-protocol.c: xdg-shell-client-protocol.h
	$(WAYLAND_SCANNER) private-code $(WLR_PROTOCOLS_DIR)/unstable/wlr-layer-shell-unstable-v1.xml $@

oneko: oneko.c oneko.h patchlevel.h mind.c mind.h toy.c toy.h $(if $(filter 1,$(USE_WAYLAND)),wayland_backend.c wayland_backend.h) $(PROTO_HDRS) $(PROTO_SRCS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ oneko.c $(EXTRA_SRCS) $(LDFLAGS) $(LDLIBS)

install: oneko
	install -Dm755 oneko $(DESTDIR)$(BINDIR)/oneko
	install -Dm644 oneko.man $(DESTDIR)$(MANDIR)/oneko.6

clean:
	rm -f oneko *.o *-client-protocol.c *-client-protocol.h
