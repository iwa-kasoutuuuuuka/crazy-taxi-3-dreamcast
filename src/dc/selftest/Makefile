TARGET = selftest.elf
OBJS = selftest.o crash.o
KOS_CFLAGS += -O2 -Wall -Wextra -std=gnu11
all: $(TARGET)
include $(KOS_BASE)/Makefile.rules
$(TARGET): $(OBJS)
	kos-cc -o $@ $^ -lm
selftest.o crash.o: crash.h
