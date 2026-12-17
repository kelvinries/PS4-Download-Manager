# Builds against the real ps4-payload-dev SDK (github.com/ps4-payload-dev/sdk), NOT the OpenOrbis
# toolchain used by the rest of this project -- a payload loaded through GoldHEN's elfldr is a
# different kind of binary than the .pkg app. Set PS4_PAYLOAD_SDK to where you installed it
# (daemon/README.md has the install steps), and PS4_HOST/PS4_PORT if your console or port differ
# from the defaults below.

PS4_HOST ?= 192.168.1.80
PS4_PORT ?= 9021

ifdef PS4_PAYLOAD_SDK
    include $(PS4_PAYLOAD_SDK)/toolchain/orbis.mk
else
    $(error PS4_PAYLOAD_SDK is undefined -- see daemon/README.md)
endif

PAYLOAD := hello.elf
SRCS    := main.c

CFLAGS := -Wall -Werror -g

all: $(PAYLOAD)

%.elf: $(SRCS)
	$(CC) $(CFLAGS) $^ -o $@

clean:
	-rm -f *.o *.elf

# Sends the payload to elfldr (already running on the console, listening on PS4_PORT) and keeps the
# connection open so its stdout prints here, live, in this terminal.
test: $(PAYLOAD)
	echo "$(USER)" | $(PS4_DEPLOY) -i -h $(PS4_HOST) -p $(PS4_PORT) $^
