obj-m := src/hid-pxn-v900.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

CC ?= cc
CFLAGS_TOOL := -Wall -Wextra -O2

.PHONY: all module tool clean install uninstall

all: module tool

module:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

tool: tools/test-input

tools/test-input: tools/test-input.c
	$(CC) $(CFLAGS_TOOL) -o $@ $<

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f tools/test-input

install: module
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install
	depmod -a

uninstall:
	rm -f /lib/modules/$(shell uname -r)/extra/src/hid-pxn-v900.ko
	depmod -a
