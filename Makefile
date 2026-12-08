# Build and flash helper around arduino-cli. Every target is a single arduino-cli command you
# can also run by hand; see docs/01-setup.md.
#
#   make compile T=t02_joystick_hat       build one sketch
#   make upload  T=t02_joystick_hat       build + flash (PORT=/dev/ttyACM0 by default)
#   make monitor                          serial monitor, Ctrl-C to quit
#   make flash   T=t02_joystick_hat       upload, then monitor
#   make all                              build every sketch (compile check)
#   make ports                            list connected boards
#
# T names a field firmware (firmware/guide, firmware/skier) or a bench test (firmware/tests/...).
# Sketches whose name contains "skier" build for the skier-side board (FQBN_SKIER),
# everything else for the M5StickS3 (FQBN_GUIDE).

CLI        ?= arduino-cli
PORT       ?= /dev/ttyACM0
BAUD       ?= 115200
T          ?= t01_board_check

FQBN_GUIDE ?= m5stack:esp32:m5stack_sticks3
# Skier-side test board, Espressif core with board defaults: SKIER_BOARD=xiao (Seeed XIAO ESP32S3,
# U.FL antenna; the skier board since RF-2) or SKIER_BOARD=qtpy (Adafruit QT Py ESP32-S3 No PSRAM,
# on-board antenna). Any other board: FQBN_SKIER=esp32:esp32:...
SKIER_BOARD ?= xiao
FQBN_SKIER_qtpy := esp32:esp32:adafruit_qtpy_esp32s3_nopsram
FQBN_SKIER_xiao := esp32:esp32:XIAO_ESP32S3
FQBN_SKIER ?= $(FQBN_SKIER_$(SKIER_BOARD))

SKETCH := $(or $(wildcard firmware/$(T)/$(T).ino),firmware/tests/$(T))
SKETCH := $(patsubst %/$(T).ino,%,$(SKETCH))
FQBN   := $(if $(findstring skier,$(T)),$(FQBN_SKIER),$(FQBN_GUIDE))
BUILD  := build/$(T)-$(word 3,$(subst :, ,$(FQBN)))
SKETCHES := guide skier $(notdir $(wildcard firmware/tests/t*))

.PHONY: compile upload monitor flash all ports clean

compile:
	$(CLI) compile --fqbn $(FQBN) --libraries libraries --build-path $(BUILD) --warnings default $(SKETCH)

upload: compile
	$(CLI) upload --fqbn $(FQBN) --port $(PORT) --input-dir $(BUILD) $(SKETCH)

monitor:
	$(CLI) monitor --port $(PORT) --config baudrate=$(BAUD)

flash: upload monitor

all:
	@for t in $(SKETCHES); do echo "== $$t"; $(MAKE) --no-print-directory compile T=$$t || exit 1; done

ports:
	$(CLI) board list

clean:
	rm -rf build
