# Build and flash helper around arduino-cli. Every target is a single arduino-cli command you
# can also run by hand; see docs/01-setup.md.
#
#   make compile T=t02_joystick2          build one sketch
#   make upload  T=t02_joystick2          build + flash (PORT=/dev/ttyACM0 by default)
#   make monitor                          serial monitor, Ctrl-C to quit
#   make flash   T=t02_joystick2          upload, then monitor
#   make all                              build every test (compile check)
#   make ports                            list connected boards
#
# Sketches whose name contains "skier" build for the skier-side board (FQBN_SKIER),
# everything else for the M5StickS3 (FQBN_GUIDE).

CLI        ?= arduino-cli
PORT       ?= /dev/ttyACM0
BAUD       ?= 115200
T          ?= t01_board_check

FQBN_GUIDE ?= m5stack:esp32:m5stack_sticks3
# Adafruit QT Py ESP32-S3 (No PSRAM), Espressif core. Its board defaults (TinyUSB CDC on boot,
# 1200-baud reset for upload) need no options. Override for another board: FQBN_SKIER=esp32:esp32:...
FQBN_SKIER ?= esp32:esp32:adafruit_qtpy_esp32s3_nopsram

SKETCH := firmware/tests/$(T)
FQBN   := $(if $(findstring skier,$(T)),$(FQBN_SKIER),$(FQBN_GUIDE))
BUILD  := build/$(T)
TESTS  := $(notdir $(wildcard firmware/tests/t*))

.PHONY: compile upload monitor flash all ports clean

compile:
	$(CLI) compile --fqbn $(FQBN) --libraries libraries --build-path $(BUILD) --warnings default $(SKETCH)

upload: compile
	$(CLI) upload --fqbn $(FQBN) --port $(PORT) --input-dir $(BUILD) $(SKETCH)

monitor:
	$(CLI) monitor --port $(PORT) --config baudrate=$(BAUD)

flash: upload monitor

all:
	@for t in $(TESTS); do echo "== $$t"; $(MAKE) --no-print-directory compile T=$$t || exit 1; done

ports:
	$(CLI) board list

clean:
	rm -rf build
