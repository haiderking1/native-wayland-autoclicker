CC ?= cc
PKG_CONFIG ?= pkg-config

CPPFLAGS += -D_GNU_SOURCE
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic
WAYLAND_CFLAGS := $(shell $(PKG_CONFIG) --cflags wayland-client)
WAYLAND_LIBS := $(shell $(PKG_CONFIG) --libs wayland-client)

TARGET := native-autoclicker
SOURCES := src/main.c src/wlr-virtual-pointer-unstable-v1-protocol.c
PREFIX ?= $(HOME)/.local

.PHONY: all clean install

all: $(TARGET)

$(TARGET): $(SOURCES) src/wlr-virtual-pointer-unstable-v1-client-protocol.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WAYLAND_CFLAGS) -Isrc $(SOURCES) -o $@ $(WAYLAND_LIBS)

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)

clean:
	$(RM) $(TARGET)
