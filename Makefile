# Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
# Build the application and deterministic tests with GCC and GNU make.
# Reference: https://www.gnu.org/software/make/manual/make.html

CC = gcc
HOSTCC = gcc
KDIR ?= /lib/modules/$(shell uname -r)/build
CPPFLAGS += -Iinclude -D_POSIX_C_SOURCE=200809L -D_FILE_OFFSET_BITS=64
CFLAGS ?= -std=c99 -Wall -Wextra -pedantic -Werror -O2 -g
LDLIBS += -lrt
SOURCES = src/main.c src/traffic.c src/buttons.c src/board.c src/logger.c src/lcd.c
OBJECTS = $(SOURCES:src/%.c=build/%.o)
TEST_SOURCES = tests/test_release.c src/traffic.c src/buttons.c src/board.c src/logger.c src/lcd.c
HEADERS = $(wildcard include/*.h)

.PHONY: all clean test smoke sanitize debug driver driver-clean
all: traffic_sim

traffic_sim: $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@

build/%.o: src/%.c $(HEADERS) Makefile
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/test_release: $(TEST_SOURCES) $(HEADERS) Makefile
	mkdir -p build
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) $(TEST_SOURCES) $(LDLIBS) -o $@

test: build/test_release build/test_lcd
	./build/test_release
	./build/test_lcd

smoke: traffic_sim
	python3 tests/test_smoke.py ./traffic_sim

sanitize:
	mkdir -p build
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -pedantic -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined $(TEST_SOURCES) $(LDLIBS) -o build/test_sanitize
	./build/test_sanitize

debug:
	$(MAKE) clean
	$(MAKE) CFLAGS='-std=c99 -Wall -Wextra -pedantic -Werror -O0 -g3'

driver:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)/driver" modules

driver-clean:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)/driver" clean

clean:
	rm -rf build traffic_sim traffic_swe350

-include $(OBJECTS:.o=.d)

# Separate executable prevents reusing objects compiled for another bitstream.
.PHONY: legacy overlay check-map
legacy: traffic_swe350
traffic_swe350: $(SOURCES) $(HEADERS) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSWE350_LEGACY $(SOURCES) $(LDLIBS) -o $@
overlay:
	dtc -I dts -O dtb -b 0 -o fpga/DE10_Standard_Computer.dtbo fpga/DE10_Standard_Computer.dts
check-map: traffic_sim traffic_swe350
	python3 tests/check_overlay.py
	python3 tests/check_overlay.py --legacy

# Host acceptance suite. Each binary runs the full interaction script.
.PHONY: verify smoke-course
smoke-course: traffic_swe350
	python3 tests/test_smoke.py ./traffic_swe350
verify: all legacy test check-map smoke smoke-course

# A partial SFTP copy may omit the test folder. Keep the app build independent.
tests/test_release.c:
	@echo "Missing tests/test_release.c. Copy the complete tests folder or extract the board archive."
	@exit 1

build/test_lcd: tests/test_lcd.c src/board.c src/traffic.c src/lcd.c $(HEADERS) Makefile
	mkdir -p build
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) tests/test_lcd.c src/board.c src/traffic.c src/lcd.c $(LDLIBS) -o $@
