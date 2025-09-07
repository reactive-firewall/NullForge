#!/usr/bin/env make -f

NAME = value
NAME2 := value2
NAME3 += value3

all: target1 target2

target1:
	@echo "Target 1"

target2:
	@echo "Target 2"
