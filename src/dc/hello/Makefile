TARGET = hello.elf
OBJS = hello.o
all: $(TARGET)
include $(KOS_BASE)/Makefile.rules
$(TARGET): $(OBJS)
	kos-cc -o $@ $^
clean:
	rm -f $(OBJS) $(TARGET)
