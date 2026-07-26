BOARD ?= plus2
APP ?= hello
PORT ?= /dev/ttyACM0

FQBN_plus2 := esp32:esp32:m5stack_stickc_plus2
FQBN_sticks3 := esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio,FlashSize=8M,PartitionScheme=default_8MB,PSRAM=opi,UploadMode=default
FQBN := $(FQBN_$(BOARD))
SKETCH := apps/$(APP)

.PHONY: compile upload monitor test

compile:
	@test -n "$(FQBN)" || { echo "Unknown BOARD '$(BOARD)' (use plus2 or sticks3)"; exit 2; }
	@test -f "$(SKETCH)/$(APP).ino" || { echo "Unknown APP '$(APP)'"; exit 2; }
	arduino-cli compile --fqbn '$(FQBN)' '$(SKETCH)'

upload: compile
	arduino-cli upload -p '$(PORT)' --fqbn '$(FQBN)' '$(SKETCH)'

monitor:
	arduino-cli monitor -p '$(PORT)' -c baudrate=115200

test:
	@set -e; for board in plus2 sticks3; do \
		for app in hello battery_monitor pomodoro; do \
			echo "==> $$board / $$app"; \
			$(MAKE) --no-print-directory compile BOARD=$$board APP=$$app; \
		done; \
	done
