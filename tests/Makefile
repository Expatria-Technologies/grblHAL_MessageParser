# Host tests for the parser, run with: make -C tests

CFLAGS += -std=gnu11 -g -Wall -Wno-missing-braces -Wno-parentheses -Wno-switch-outside-range -Wno-unused-function
CFLAGS += -fsanitize=address,undefined -fno-sanitize-recover=undefined
BUILD ?= build

.PHONY: test compile clean

test: $(BUILD)/test_parser compile
	$(BUILD)/test_parser

$(BUILD)/test_parser: test_parser.c ../parser.c ../parser.h ../grbl.h ../i2c_interface.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -DPARSER_SERIAL_ENABLE -I.. test_parser.c ../parser.c -lm -o $@

# The other configurations only have to compile.
compile:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -DPARSER_I2C_ENABLE -c ../parser.c -o $(BUILD)/i2c.o
	$(CC) $(CFLAGS) -DPARSER_SERIAL_ENABLE -DPARSER_I2C_ENABLE -c ../parser.c -o $(BUILD)/both.o

clean:
	rm -rf $(BUILD)
