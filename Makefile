# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C)  2026  The waynet Authors

.DEFAULT_GOAL := help
CC := gcc
INCL := -I./include -I./third-party -I./config
PKGS := libmnl
CFLAGS := -std=gnu23 -Wall -Wextra $(INCL) $(shell pkg-config --cflags $(PKGS))
DEPFLAGS := -MMD -MP
LDLIBS := $(shell pkg-config --libs $(PKGS))

BUILDDIR := ./build
SRCDIR := ./src

MODULES := net json setup main

SRCS := $(addprefix $(SRCDIR)/, $(addsuffix .c, $(MODULES)))
OBJS := $(addprefix $(BUILDDIR)/, $(addsuffix .o, $(MODULES)))
DEPS := $(OBJS:.o=.d)

TARGET := $(BUILDDIR)/waynet

help:
	@echo "waynet Makefile"
	@echo "Targets:"
	@echo "    make release      Build waynet for release"
	@echo "    make debug        Build waynet for debug"
	@echo "    make run          Build waynet for debug and run"
	@echo "    make help         Print this message"
	@echo "    make clean        Remove waynet to be rebuilt later"

run: debug
	$(TARGET)

release: CFLAGS += -O3
release: __all

debug: CFLAGS += -g
debug: __all

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	$(CC) -c $(CFLAGS) $(DEPFLAGS) -o $@ $<

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

clean:
	rm -rf $(BUILDDIR)

__all: $(TARGET)

-include $(DEPS)

.PHONY: release debug help clean run
