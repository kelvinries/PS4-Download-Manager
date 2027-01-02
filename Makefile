# PS4 Download Manager (host build first)
#   make          build/host/ps4dm_host, the app for a PC: the page and the downloader, HTTP links only
#   make test     the tests that do not need a console
#   make clean

BUILD := build/host
GEN   := $(BUILD)/gen
CC    ?= clang
CFLAGS := -std=c11 -Wall -Wextra -Wframe-larger-than=8192 -O2 -g -Isrc -I$(GEN) -D_DEFAULT_SOURCE -Wno-format-truncation

# HTTPS comes from OpenSSL (apt install libssl-dev pkg-config). Without it the build speaks plain HTTP only.
HAVE_SSL := $(shell pkg-config --exists openssl 2>/dev/null && echo 1)
ifeq ($(OWN_TLS),1)
CFLAGS += -DPS4DM_OWN_TLS
LIBS   := -lpthread
else ifeq ($(HAVE_SSL),1)
CFLAGS += -DHAVE_OPENSSL $(shell pkg-config --cflags openssl)
LIBS   := -lpthread $(shell pkg-config --libs openssl)
else
$(warning OpenSSL not found: this build will have no HTTPS. Run: sudo apt install libssl-dev pkg-config)
LIBS   := -lpthread
endif

CORE := src/util.c src/log.c src/json.c src/ui_text.c src/errtr.c src/http.c src/probe.c src/dns.c src/compat.c src/zipx.c src/crypt.c src/x509.c src/tls.c src/qr.c src/ui.c src/ui_anime.c src/filme.c src/tvfilme.c src/ui_ouro.c src/ui_azul.c src/ui_aurora.c src/ui_rubi.c src/ui_painel.c src/ui_ondas.c src/type.c src/theme.c src/webio.c src/viewkey.c src/inflate.c src/lzma.c src/vfile.c src/readahead.c src/arc_tar.c src/arc_7z.c src/arc_rar.c src/arcx.c src/extract.c src/fs.c src/history.c src/exhistory.c src/settings.c src/resolve.c src/torbox.c src/dl.c src/pkg.c src/pkgdel.c src/auto.c src/stubs.c
APP  := $(CORE) src/screen.c src/tvanim.c src/tvpad.c src/update.c src/usage.c src/web.c src/main.c

.PHONY: all test test-view test-theme test-x509 test-auth test-torrent test-https test-zip test-arc clean
all: $(BUILD)/ps4dm_host

$(GEN)/web_fonts.h: $(wildcard web/fontes/*.woff) tools/embed_fonts.py
	@mkdir -p $(GEN)
	python3 tools/embed_fonts.py web $@

$(GEN)/web_themes.h: web/index.html $(wildcard web/tema-*.css web/tema-*.js) tools/embed_themes.py
	@mkdir -p $(GEN)
	python3 tools/embed_themes.py web $@

$(GEN)/view_page.h: web/index.html $(wildcard web/tema-*.css web/tema-*.js) tools/embed_view.py
	@mkdir -p $(GEN)
	python3 tools/embed_view.py web $@

$(GEN)/certs_pem.h: certs/mozilla-roots.pem tools/embed_web.py
	@mkdir -p $(GEN)
	python3 tools/embed_web.py $< $@ CERTS_PEM

$(BUILD)/ps4dm_host: $(APP) $(wildcard src/*.h) $(GEN)/web_fonts.h $(GEN)/web_themes.h $(GEN)/certs_pem.h
	$(CC) $(CFLAGS) $(APP) $(LIBS) -o $@

test: $(GEN)/web_fonts.h $(GEN)/web_themes.h $(GEN)/certs_pem.h
	$(CC) $(CFLAGS) src/json.c src/http.c src/log.c tests/test_parse.c $(LIBS) -o $(BUILD)/test_parse
	./$(BUILD)/test_parse
	$(CC) $(CFLAGS) src/http.c src/log.c src/json.c src/util.c src/crypt.c src/resolve.c tests/test_resolve.c $(LIBS) -o $(BUILD)/test_resolve
	./$(BUILD)/test_resolve
	$(CC) $(CFLAGS) src/util.c src/log.c src/json.c src/fs.c tests/test_fs.c $(LIBS) -o $(BUILD)/test_fs
	./$(BUILD)/test_fs > $(BUILD)/test_fs.out || (cat $(BUILD)/test_fs.out; false)
	grep checks $(BUILD)/test_fs.out
	$(CC) $(CFLAGS) $(CORE) tests/test_dl_local.c $(LIBS) -o $(BUILD)/test_dl_local
	./$(BUILD)/test_dl_local > $(BUILD)/test_dl_local.out || (grep -E "FAIL|checks" $(BUILD)/test_dl_local.out; false)
	grep checks $(BUILD)/test_dl_local.out
	$(CC) $(CFLAGS) -DPS4DM_TEST_LSTAT $(CORE) tests/test_dl_local.c $(LIBS) -o $(BUILD)/test_dl_lstat
	./$(BUILD)/test_dl_lstat > $(BUILD)/test_dl_lstat.out || (grep -E "FAIL|checks" $(BUILD)/test_dl_lstat.out; false)
	grep checks $(BUILD)/test_dl_lstat.out
	$(CC) $(CFLAGS) $(CORE) tests/test_dl_passive.c $(LIBS) -o $(BUILD)/test_dl_passive
	./$(BUILD)/test_dl_passive > $(BUILD)/test_dl_passive.out || (cat $(BUILD)/test_dl_passive.out; false)
	grep checks $(BUILD)/test_dl_passive.out
	$(CC) $(CFLAGS) $(CORE) tests/test_dl_daemon.c $(LIBS) -o $(BUILD)/test_dl_daemon
	./$(BUILD)/test_dl_daemon > $(BUILD)/test_dl_daemon.out || (cat $(BUILD)/test_dl_daemon.out; false)
	grep checks $(BUILD)/test_dl_daemon.out
	$(CC) $(CFLAGS) $(CORE) src/update.c tests/test_update.c $(LIBS) -o $(BUILD)/test_update
	./$(BUILD)/test_update
	$(CC) $(CFLAGS) $(CORE) src/usage.c tests/test_usage.c $(LIBS) -o $(BUILD)/test_usage
	./$(BUILD)/test_usage
	$(CC) $(CFLAGS) $(CORE) tests/test_torbox.c $(LIBS) -o $(BUILD)/test_torbox
	./$(BUILD)/test_torbox
	$(CC) $(CFLAGS) $(CORE) tests/test_auto.c $(LIBS) -o $(BUILD)/test_auto
	./$(BUILD)/test_auto
	$(CC) $(CFLAGS) src/util.c src/log.c src/json.c src/fs.c src/settings.c src/history.c src/exhistory.c tests/test_settings.c $(LIBS) -o $(BUILD)/test_settings
	./$(BUILD)/test_settings
	$(CC) $(CFLAGS) src/util.c src/log.c src/json.c src/fs.c src/pkgdel.c tests/test_pkgdel.c $(LIBS) -o $(BUILD)/test_pkgdel
	./$(BUILD)/test_pkgdel
	$(CC) $(CFLAGS) src/crypt.c tests/test_gcm.c -o $(BUILD)/test_gcm
	./$(BUILD)/test_gcm
	python3 tools/check_i18n.py
	$(MAKE) test-x509

test-https: all
	sh tests/https_e2e.sh $(BUILD)/ps4dm_host
	$(MAKE) OWN_TLS=1 BUILD=build/owntls build/owntls/ps4dm_host
	OWN_TLS=1 sh tests/https_e2e.sh build/owntls/ps4dm_host
	OWN_TLS=1 KEYSPEC="ec -pkeyopt ec_paramgen_curve:prime256v1" sh tests/https_e2e.sh build/owntls/ps4dm_host

test-zip: all
	sh tests/zip_e2e.sh $(BUILD)/ps4dm_host

test-arc: all
	sh tests/arc_e2e.sh $(BUILD)/ps4dm_host

test-x509:
	D=$$(mktemp -d) && python3 -I tests/gen_x509.py $$D && $(CC) $(CFLAGS) src/x509.c src/crypt.c tests/test_x509.c -o $(BUILD)/test_x509 && ./$(BUILD)/test_x509 $$D

test-auth: all
	sh tests/auth_e2e.sh $(BUILD)/ps4dm_host

test-features: all
	sh tests/features_e2e.sh $(BUILD)/ps4dm_host

$(BUILD)/view_host: $(CORE) src/view.c tests/view_host.c $(wildcard src/*.h) $(GEN)/view_page.h $(GEN)/web_fonts.h $(GEN)/certs_pem.h
	$(CC) $(CFLAGS) $(CORE) src/view.c tests/view_host.c $(LIBS) -o $@

test-view: all $(BUILD)/view_host
	sh tests/view_e2e.sh $(BUILD)/ps4dm_host $(BUILD)/view_host

test-theme: all
	sh tests/theme_e2e.sh $(BUILD)/ps4dm_host

test-torbox-web: all
	sh tests/torbox_web_e2e.sh $(BUILD)/ps4dm_host

test-upload: all
	sh tests/upload_e2e.sh $(BUILD)/ps4dm_host

test-torrent:
	python3 -I tests/torrent_magnet.py

clean:
	rm -rf build

test-ext: all
	node tests/ext_e2e.js extension $(BUILD)/ps4dm_host
