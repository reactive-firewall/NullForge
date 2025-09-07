#!/usr/bin/env make -f

%.o: %.c
	@echo "Compiling $< to $@"

prog: main.o utils.o
	@echo "Linking $^ to $@"

%.c:
	@true
