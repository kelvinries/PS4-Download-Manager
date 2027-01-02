# Builds the real daemon (step 3): the same download engine as the main app (src/dl.c and what it
# needs), as a standalone payload for the ps4-payload-dev/sdk toolchain -- NOT OpenOrbis, see
# daemon/README.md. Set PS4_PAYLOAD_SDK to where you installed it, and PS4_HOST if your console
# differs from the default below.
#
# This is the biggest, least-tested step of the daemon plan so far: the first time this builds
# clean is not a given. If `make` fails here, paste the FULL output back -- most likely culprits are
# a function or header this toolchain's libc does not have that OpenOrbis's does, which gets fixed
# in src/ once we see the actual error, not guessed in advance.

PS4_HOST ?= 192.168.1.80
PS4_PORT ?= 9021

ifdef PS4_PAYLOAD_SDK
    include $(PS4_PAYLOAD_SDK)/toolchain/orbis.mk
else
    $(error PS4_PAYLOAD_SDK is undefined -- see daemon/README.md)
endif

PAYLOAD := ps4dm-daemon.elf
HERE    := $(abspath ..)/..
SRC     := $(HERE)/src
GEN     := gen

# The same subset of src/*.c the app needs for the plain download queue: no screen/QR (ui.c,
# screen.c, qr.c), no web page or API (web.c), no PKG install (pkg.c), no home
# screen tile (that needs stubs.c, launcher.h, and only web.c/main.c use it) -- dl.c does
# not call any of that. TorBox's tb_file_link() is still linked in (dl.c calls it unconditionally for
# every URL) but never started (no tb_init()), so a TorBox link just isn't recognised as one yet --
# a current, documented gap, not a crash.
#
# 0.15.33 (experimental): archive extraction (extract.c, exhistory.c and the arcx/arc_*/zipx/inflate/
# lzma/vfile/readahead decoders) is now built in too -- step 1 of moving extraction into the daemon
# (daemon/README.md, item 9). Compiled and linked only at this step: nothing in main.c calls it yet.
SRCS := main.c \
    $(SRC)/dl.c $(SRC)/fs.c $(SRC)/history.c $(SRC)/http.c $(SRC)/log.c $(SRC)/resolve.c \
    $(SRC)/settings.c $(SRC)/torbox.c $(SRC)/crypt.c $(SRC)/ui_text.c $(SRC)/util.c $(SRC)/json.c \
    $(SRC)/tls.c $(SRC)/x509.c $(SRC)/dns.c $(SRC)/compat.c \
    $(SRC)/extract.c $(SRC)/exhistory.c $(SRC)/arcx.c $(SRC)/arc_rar.c $(SRC)/arc_7z.c \
    $(SRC)/arc_tar.c $(SRC)/zipx.c $(SRC)/inflate.c $(SRC)/lzma.c $(SRC)/vfile.c $(SRC)/readahead.c \
    $(SRC)/pkg_probe.c $(SRC)/auto.c $(SRC)/pkg.c $(SRC)/pkgdel.c \
    $(SRC)/view.c $(SRC)/viewkey.c $(SRC)/webio.c $(SRC)/theme.c $(SRC)/errtr.c

CFLAGS := -Wall -std=gnu11 -O2 -DPS4DM_ORBIS -DPS4DM_DAEMON -DPS4DM_NEED_GETENTROPY_SHIM -DPS4DM_OWN_TLS -DSSL_POOL=4194304 -DHTTP_POOL=4194304 \
    -I$(SRC) -I$(GEN)

all: $(PAYLOAD)

$(GEN)/certs_pem.h:
	mkdir -p $(GEN)
	python3 $(HERE)/tools/embed_web.py $(HERE)/certs/mozilla-roots.pem $(GEN)/certs_pem.h CERTS_PEM

$(GEN)/view_page.h: $(wildcard $(HERE)/web/index.html $(HERE)/web/tema-*) $(HERE)/tools/embed_view.py
	mkdir -p $(GEN)
	python3 $(HERE)/tools/embed_view.py $(HERE)/web $@

$(GEN)/web_fonts.h: $(wildcard $(HERE)/web/fontes/*.woff) $(HERE)/tools/embed_fonts.py
	mkdir -p $(GEN)
	python3 $(HERE)/tools/embed_fonts.py $(HERE)/web $@

$(PAYLOAD): $(SRCS) $(wildcard $(SRC)/*.h) $(GEN)/certs_pem.h $(GEN)/view_page.h $(GEN)/web_fonts.h
	$(CC) $(CFLAGS) $(SRCS) -o $@

clean:
	-rm -rf *.o *.elf $(GEN)

# The simpler way (your GoldHEN's own PayLoader Server, port 9090 -- see daemon/README.md): sends
# the payload and returns immediately (no live output; check /data/ps4dm/daemon.txt over FTP instead,
# same as the hello-world step).
send: $(PAYLOAD)
	nc $(PS4_HOST) 9090 < $(PAYLOAD)

# Plan B, if 9090 is not available (needs elfldr already running on the console -- daemon/README.md,
# step 2): keeps the connection open so stdout (our log_line() calls also print there) shows here.
test: $(PAYLOAD)
	echo "$(USER)" | $(PS4_DEPLOY) -i -h $(PS4_HOST) -p $(PS4_PORT) $^
