#!/bin/bash
# Builds the ext4 root filesystem for real Debian arm64 Firefox ESR (Gecko +
# SpiderMonkey + WebRender) running natively inside gx/LKL on Nintendo Switch,
# and supports running it on the PC test bench under qemu-aarch64-static.
#
#   docker exec f2s-gx bash /project/gx/build-firefox.sh [full [url]]
set -u

SRC=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/work/gx-out}
ROOT=$OUT/firefox-root
IMAGE=$OUT/firefox-full-switch.ext4
QEMU=qemu-aarch64-static
ARM64_LIB=/usr/lib/aarch64-linux-gnu
ARM64_LD=$ARM64_LIB/ld-linux-aarch64.so.1
FIREFOX_DIR=/usr/lib/firefox-esr
FIREFOX_BIN=$FIREFOX_DIR/firefox-esr

[ -x "$FIREFOX_BIN" ] || { echo "no arm64 firefox-esr in this container"; exit 1; }

# Single-process + Wayland + no-sandbox flags for Horizon OS / gx (no fork()).
FULL_FLAGS="--no-remote --profile /root --width 1280 --height 720"
# Address bar coordinates for gx (-A)
FULL_ADDRESS=220,44,1080,78

if [ ! -e "$IMAGE" ] || [ "$0" -nt "$IMAGE" ] || [ "$FIREFOX_BIN" -nt "$IMAGE" ]; then
	echo "== firefox-esr root filesystem"
	rm -rf "$ROOT"
	mkdir -p "$ROOT"/{proc,sys,dev,tmp,run,root,lib,etc/ssl/certs,usr/lib,usr/share/gx,usr/share/fonts,usr/share/glib-2.0}
	mkdir -p "$ROOT/usr/lib/aarch64-linux-gnu"

	cp -a "$FIREFOX_DIR" "$ROOT/usr/lib/" || exit 1
	# Enable MOZ_FORCE_DISABLE_E10S=1 in release libxul.so (single-process mode, no fork() on Switch)
	python3 - "$ROOT/usr/lib/firefox-esr/libxul.so" <<'PY' || exit 1
import struct, sys
path = sys.argv[1]
data = bytearray(open(path, "rb").read())
needle = b"MOZ_FORCE_DISABLE_E10S\x00"
str_off = data.find(needle)
assert str_off != -1, "MOZ_FORCE_DISABLE_E10S string not found in libxul.so"
e_phoff = struct.unpack_from("<Q", data, 32)[0]
e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
text_off = text_va = text_sz = 0
for idx in range(e_phnum):
    off = e_phoff + idx * e_phentsize
    p_type, p_flags, p_offset, p_vaddr, _, p_filesz, _, _ = struct.unpack_from("<IIQQQQQQ", data, off)
    if p_type == 1 and (p_flags & 1):
        text_off, text_va, text_sz = p_offset, p_vaddr, p_filesz
        break
assert text_sz > 0
target_page, target_lo = str_off & ~0xfff, str_off & 0xfff
count = 0
for i in range(0, text_sz - 16, 4):
    insn = struct.unpack_from("<I", data, text_off + i)[0]
    if (insn & 0x9f000000) == 0x90000000:
        rd = insn & 0x1f
        imm = (((insn >> 5) & 0x7ffff) << 2) | ((insn >> 29) & 0x3)
        if imm & (1 << 20): imm -= (1 << 21)
        pc = text_va + i
        if ((pc & ~0xfff) + (imm << 12)) == target_page:
            n2 = struct.unpack_from("<I", data, text_off + i + 4)[0]
            if (n2 & 0xffc00000) == 0x91000000 and ((n2 >> 5) & 0x1f) == rd and ((n2 >> 10) & 0xfff) == target_lo:
                # Replace preceding `ldrb w8, [x8]` (0x39400108) with `mov w8, #1` (0x52800028)
                for back in range(1, 7):
                    pos = text_off + i - back * 4
                    if struct.unpack_from("<I", data, pos)[0] == 0x39400108:
                        struct.pack_into("<I", data, pos, 0x52800028)
                        print(f"Patched libxul.so ldrb->mov w8,#1 at vaddr {hex(pc - back * 4)}")
                        count += 1
                        break
assert count >= 1, "Failed to locate MOZ_FORCE_DISABLE_E10S gate in libxul.so"
open(path, "wb").write(data)
PY
	mkdir -p "$ROOT/usr/lib/firefox-esr/defaults/pref" "$ROOT/etc/firefox-esr"
	cat >"$ROOT/usr/lib/firefox-esr/defaults/pref/firefox2switch.js" <<'EOF'
// Firefox2Switch: single-process (non-e10s, non-Fission) & low-memory config for Nintendo Switch (LKL + gx)
pref("browser.tabs.remote.autostart", false);
pref("browser.tabs.remote.autostart.2", false);
pref("browser.tabs.remote.force-disable", true);
pref("browser.tabs.remote.separateFileUriProcess", false);
pref("browser.tabs.remote.separatePrivilegedMozillaWebContentProcess", false);
pref("browser.tabs.remote.separatePrivilegedContentProcess", false);
pref("fission.autostart", false);
pref("fission.autostart.session", false);
pref("extensions.webextensions.remote", false);
pref("dom.ipc.processCount", 1);
pref("dom.ipc.forkserver.enable", false);
pref("layers.gpu-process.enabled", false);
pref("layers.omtp.enabled", false);
pref("media.rdd-process.enabled", false);
pref("media.rdd-ffmpeg.enabled", false);
pref("media.rdd-ffvpx.enabled", false);
pref("media.rdd-opus.enabled", false);
pref("media.rdd-theora.enabled", false);
pref("media.rdd-vorbis.enabled", false);
pref("media.rdd-vpx.enabled", false);
pref("media.rdd-wav.enabled", false);
pref("media.utility-process.enabled", false);
pref("media.utility-ffmpeg.enabled", false);
pref("media.utility-ffvpx.enabled", false);
pref("media.utility-opus.enabled", false);
pref("media.utility-vorbis.enabled", false);
pref("media.utility-wav.enabled", false);
pref("media.audioipc.pool_size", 1);
pref("network.process.enabled", false);
pref("security.sandbox.gmp.level", 0);
pref("security.sandbox.rdd.level", 0);
pref("security.sandbox.socket.level", 0);
pref("browser.cache.disk.capacity", 32768);
pref("browser.cache.memory.capacity", 32768);
pref("browser.sessionhistory.max_total_viewers", 1);
pref("browser.shell.checkDefaultBrowser", false);
pref("browser.startup.homepage_override.mstone", "ignore");
pref("browser.aboutwelcome.enabled", false);
pref("datareporting.policy.dataSubmissionEnabled", false);
pref("datareporting.healthreport.uploadEnabled", false);
pref("toolkit.telemetry.enabled", false);
pref("app.update.enabled", false);
pref("extensions.pocket.enabled", false);
pref("widget.dmabuf.force-enabled", false);
pref("gfx.webrender.software", true);
pref("dom.max_script_run_time", 0);
pref("dom.max_chrome_script_run_time", 0);
// Switch performance & stability: enable Baseline + IonMonkey + Wasm JIT on-thread
// (concurrent_recompilation=false keeps 0 extra compiler threads under Horizon's 96-thread limit)
pref("javascript.options.ion", true);
pref("javascript.options.baselinejit", true);
pref("javascript.options.wasm_ionjit", false);
pref("javascript.options.wasm_baselinejit", true);
pref("javascript.options.concurrent_recompilation", false);
pref("javascript.options.mem.high_water_mark", 64);
pref("image.multithreaded_decoding.limit", 1);
pref("dom.workers.maxPerDomain", 1);
pref("dom.serviceWorkers.enabled", false);
pref("dom.indexedDB.enabled", false);
pref("dom.push.enabled", false);
pref("media.peerconnection.enabled", false);
pref("media.gmp-provider.enabled", false);
pref("media.eme.enabled", false);
pref("media.gmp-gmpopenh264.enabled", false);
pref("media.gmp-widevinecdm.enabled", false);
pref("media.gmp.decoder.enabled", false);
pref("accessibility.force_disabled", 1);
// Route <input type="file"> through lightweight GtkFileChooserNative intercepted by libgxfilepicker.so
pref("widget.use-xdg-desktop-portal.file-picker", 1);
pref("browser.download.useDownloadDir", true);
pref("browser.download.folderList", 1);
// Use RAM cache instead of SD card disk cache (eliminates Cache2 & BgIOThreadPool threads)
pref("browser.cache.disk.enable", false);
pref("browser.cache.memory.enable", true);
// Disable popups/tooltips/autocomplete dropdowns (each Wayland popup spawns 4 WebRender threads)
pref("browser.urlbar.maxRichResults", 0);
pref("browser.urlbar.suggest.history", false);
pref("browser.urlbar.suggest.bookmark", false);
pref("browser.urlbar.suggest.openpage", false);
pref("browser.urlbar.suggest.searches", false);
pref("browser.urlbar.suggest.topsites", false);
pref("browser.urlbar.suggest.engines", false);
pref("browser.urlbar.showSearchSuggestionsFirst", false);
pref("browser.urlbar.quicksuggest.enabled", false);
pref("browser.urlbar.suggest.quicksuggest.sponsored", false);
pref("browser.urlbar.suggest.quicksuggest.nonsponsored", false);
pref("browser.search.suggest.enabled", false);
pref("dom.popup_maximum", 1);
pref("browser.tabs.warnOnClose", false);
pref("browser.formfill.enable", false);
pref("browser.chrome.toolbar_tips", false);
pref("browser.tabs.hoverPreview.enabled", false);
pref("browser.tabs.hoverPreview.showThumbnails", false);
pref("ui.tooltipDelay", 999999);
// Disable SafeBrowsing, tracking lists, prefetching, HTTP/3, and Glean telemetry threads
pref("browser.safebrowsing.enabled", false);
pref("browser.safebrowsing.malware.enabled", false);
pref("browser.safebrowsing.phishing.enabled", false);
pref("browser.safebrowsing.downloads.enabled", false);
pref("browser.safebrowsing.blockedURIs.enabled", false);
pref("browser.safebrowsing.downloads.remote.enabled", false);
pref("browser.safebrowsing.provider.google.updateURL", "");
pref("browser.safebrowsing.provider.google4.updateURL", "");
pref("browser.safebrowsing.provider.mozilla.updateURL", "");
pref("privacy.trackingprotection.enabled", false);
pref("privacy.trackingprotection.socialtracking.enabled", false);
pref("network.dns.disablePrefetch", true);
pref("network.dns.disablePrefetchFromHTTPS", true);
pref("network.dns.disableIPv6", true);
pref("network.dns.max_high_priority_threads", 1);
pref("network.dns.max_any_priority_threads", 1);
pref("places.history.enabled", false);
pref("network.predictor.enabled", false);
pref("network.prefetch-next", false);
pref("network.http.http3.enabled", false);
pref("network.http.speculative-parallel-limit", 0);
pref("network.http.max-connections", 24);
pref("network.http.max-persistent-connections-per-server", 6);
pref("network.http.max-urgent-start-excessive-connections-per-host", 3);
pref("network.http.keep-alive.timeout", 30);
pref("network.dnsCacheExpiration", 300);
// Ultra-light 30 FPS profile: reduced motion, no AV1 multi-thread decode, no RemoteSettings/OCSP/bfcache
pref("layout.frame_rate", 30);
pref("general.smoothScroll", false);
pref("ui.prefersReducedMotion", 1);
pref("dom.maxHardwareConcurrency", 1);
pref("dom.workers.maxPerDomain.chrome", 1);
pref("javascript.options.helper_thread_count", 1);
pref("media.av1.enabled", false);
pref("media.ffmpeg.enabled", true);
pref("media.ffmpeg.low-latency.enabled", true);
pref("media.ffvpx.enabled", true);
pref("media.ffvpx.low-latency.enabled", true);
pref("media.num-decode-threads", 1);
pref("media.cubeb.backend", "alsa");
pref("media.cubeb.sandbox", false);
pref("dom.w3c_touch_events.enabled", 0);
pref("media.autoplay.default", 5);
pref("media.hardware-video-decoding.enabled", false);
pref("media.navigator.enabled", false);
pref("media.webspeech.synth.enabled", false);
pref("media.webspeech.recognition.enable", false);
pref("gfx.canvas.accelerated", false);
pref("layout.css.backdrop-filter.enabled", false);
pref("browser.cache.memory.capacity", 98304);
pref("browser.cache.memory.max_entry_size", 16384);
pref("image.mem.decode_bytes_at_a_time", 262144);
pref("image.mem.discardable", true);
pref("nglayout.initialpaint.delay", 0);
pref("nglayout.initialpaint.delay_in_oopif", 0);
pref("network.http.pacing.requests.enabled", false);
pref("browser.sessionhistory.max_entries", 5);
pref("browser.sessionhistory.max_total_viewers", 0);
pref("extensions.systemAddon.update.enabled", false);
pref("extensions.blocklist.enabled", false);
pref("extensions.getAddons.cache.enabled", false);
pref("security.OCSP.enabled", 0);
pref("security.remote_settings.crlite_filters.enabled", false);
pref("services.settings.poll_interval", 31536000);
pref("browser.newtabpage.enabled", false);
pref("browser.region.network.url", "");
pref("captivedetect.canonicalURL", "");
pref("network.captive-portal-service.enabled", false);
pref("network.connectivity-service.enabled", false);
pref("dom.battery.enabled", false);
pref("dom.gamepad.enabled", false);
pref("browser.sessionstore.interval", 3600000);
pref("browser.sessionstore.max_tabs_undo", 0);
pref("browser.sessionstore.max_windows_undo", 0);
pref("telemetry.fog.enabled", false);
pref("toolkit.telemetry.unified", false);
pref("toolkit.telemetry.archive.enabled", false);
pref("toolkit.telemetry.bhrPing.enabled", false);
pref("toolkit.telemetry.firstShutdownPing.enabled", false);
pref("toolkit.telemetry.newProfilePing.enabled", false);
pref("toolkit.telemetry.reportingpolicy.firstRun", false);
pref("toolkit.telemetry.shutdownPingSender.enabled", false);
pref("toolkit.telemetry.updatePing.enabled", false);
pref("toolkit.telemetry.pioneer-new-studies-available", false);
pref("app.shield.optoutstudies.enabled", false);
pref("browser.ping-centre.telemetry", false);
pref("browser.newtabpage.activity-stream.feeds.telemetry", false);
pref("browser.newtabpage.activity-stream.telemetry", false);
pref("browser.newtabpage.activity-stream.feeds.topsites", false);
pref("browser.newtabpage.activity-stream.feeds.section.topstories", false);
pref("browser.newtabpage.activity-stream.showSponsored", false);
pref("browser.newtabpage.activity-stream.showSponsoredTopSites", false);
pref("identity.fxaccounts.enabled", false);
pref("browser.search.update", false);
pref("browser.translations.enable", false);
pref("browser.ml.enable", false);
pref("browser.ml.chat.enabled", false);
pref("browser.ml.linkPreview.enabled", false);
pref("extensions.ml.enabled", false);
pref("network.http.rcwn.enabled", false);
// Use Firefox for Android Mobile User-Agent so YouTube/Google serve lightweight mobile layouts
pref("general.useragent.override", "Mozilla/5.0 (Android 14; Mobile; rv:153.0) Gecko/153.0 Firefox/153.0");
pref("ui.systemUsesDarkTheme", 1);
EOF
	cp "$ROOT/usr/lib/firefox-esr/defaults/pref/firefox2switch.js" "$ROOT/etc/firefox-esr/firefox-esr.js"
	mkdir -p "$ROOT/usr/share/firefox-esr/browser/defaults/preferences" "$ROOT/usr/share/firefox-esr/distribution" "$ROOT/etc/firefox/policies"
	cp "$ROOT/usr/lib/firefox-esr/defaults/pref/firefox2switch.js" "$ROOT/usr/share/firefox-esr/browser/defaults/preferences/firefox2switch.js"
	cat >"$ROOT/usr/share/firefox-esr/distribution/policies.json" <<'EOF'
{
  "policies": {
    "DisableTelemetry": true,
    "DisableFirefoxStudies": true,
    "DisablePocket": true,
    "DisableAppUpdate": true,
    "DisableFeedbackCommands": true,
    "DisableFirefoxAccounts": true,
    "DisableFormHistory": true,
    "OfferToSaveLogins": false,
    "PasswordManagerEnabled": false,
    "EnableTrackingProtection": { "Value": false, "Locked": true },
    "NetworkPrediction": false,
    "SearchSuggestEnabled": false
  }
}
EOF
	cp "$ROOT/usr/share/firefox-esr/distribution/policies.json" "$ROOT/etc/firefox/policies/policies.json"

	# Collect every shared library needed by firefox-esr and its internal .so modules
	echo "== collecting arm64 shared libraries"
	LIBS_LIST=$(mktemp)
	for bin in "$FIREFOX_BIN" "$FIREFOX_DIR"/*.so \
		$ARM64_LIB/libavcodec.so.59 $ARM64_LIB/libavutil.so.57 $ARM64_LIB/libswresample.so.4; do
		[ -e "$bin" ] || continue
		$QEMU $ARM64_LD --library-path "$FIREFOX_DIR:$ARM64_LIB" --list "$bin" 2>/dev/null \
			| awk '$2 == "=>" && $3 ~ /^\// { print $3 }' >>"$LIBS_LIST"
	done
	# Add runtime-loaded GTK3, Wayland, NSS, GdkPixbuf, and FFmpeg (H.264/AAC/MP4) codec libraries
	for extra in \
		$ARM64_LIB/libsoftokn3.so $ARM64_LIB/libfreebl3.so $ARM64_LIB/libfreeblpriv3.so \
		$ARM64_LIB/libnssckbi.so $ARM64_LIB/libnssdbm3.so $ARM64_LIB/libsqlite3.so.0 \
		$ARM64_LIB/libnss_*.so.2 $ARM64_LIB/libgcc_s.so.1 \
		$ARM64_LIB/libwayland-client.so.0 $ARM64_LIB/libwayland-egl.so.1 $ARM64_LIB/libwayland-cursor.so.0 \
		$ARM64_LIB/libgtk-3.so.0 $ARM64_LIB/libgdk-3.so.0 $ARM64_LIB/libxkbcommon.so.0 \
		$ARM64_LIB/libdbus-1.so.3 $ARM64_LIB/libdbus-glib-1.so.2 \
		$ARM64_LIB/libepoxy.so.0 $ARM64_LIB/libatk-1.0.so.0 $ARM64_LIB/libatk-bridge-2.0.so.0 \
		$ARM64_LIB/libavcodec.so.59 $ARM64_LIB/libavutil.so.57 $ARM64_LIB/libswresample.so.4; do
		[ -e "$extra" ] && echo "$extra" >>"$LIBS_LIST"
	done

	sort -u "$LIBS_LIST" | while read -r lib; do
		[ -e "$lib" ] || continue
		# Skip libraries already inside /usr/lib/firefox-esr
		case "$lib" in
			/usr/lib/firefox-esr/*) continue ;;
		esac
		cp -L "$lib" "$ROOT/lib/" || true
	done
	rm -f "$LIBS_LIST"

	cp -L $ARM64_LD "$ROOT/lib/ld-linux-aarch64.so.1" || exit 1

	# GdkPixbuf loaders & GLib schemas (needed by GTK3 UI)
	if [ -d "$ARM64_LIB/gdk-pixbuf-2.0" ]; then
		cp -rL "$ARM64_LIB/gdk-pixbuf-2.0" "$ROOT/usr/lib/aarch64-linux-gnu/" || true
		for loader in "$ARM64_LIB"/gdk-pixbuf-2.0/*/loaders/*.so; do
			[ -e "$loader" ] || continue
			$QEMU $ARM64_LD --list "$loader" 2>/dev/null \
				| awk '$2 == "=>" && $3 ~ /^\// { print $3 }' \
				| while read -r l; do [ -e "$l" ] && cp -nL "$l" "$ROOT/lib/" || true; done
		done
		if [ -x "$ARM64_LIB/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders" ]; then
			$QEMU "$ARM64_LIB/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders" \
				>"$ROOT/usr/lib/aarch64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders.cache" 2>/dev/null || true
		fi
	fi
	if [ -d /usr/share/glib-2.0/schemas ]; then
		cp -rL /usr/share/glib-2.0/schemas "$ROOT/usr/share/glib-2.0/" || true
		if [ -x "$ARM64_LIB/glib-2.0/glib-compile-schemas" ]; then
			$QEMU "$ARM64_LIB/glib-2.0/glib-compile-schemas" "$ROOT/usr/share/glib-2.0/schemas" 2>/dev/null || true
		fi
	fi
	[ -d /usr/share/mime ] && cp -rL /usr/share/mime "$ROOT/usr/share/" || true

	# Replace libEGL / libGLESv2 with gx host GPU shims
	for lib in libEGL.so.1 libGLESv2.so.2; do
		[ ! -e "$OUT/sysroot/lib/$lib" ] || cp "$OUT/sysroot/lib/$lib" "$ROOT/lib/" || exit 1
	done
	[ ! -e "$OUT/sysroot/lib/libgxvideo.so" ] || cp "$OUT/sysroot/lib/libgxvideo.so" "$ROOT/lib/" || exit 1

	# Build gx's ALSA shim (libasound.so.2) matching Firefox's snd_* imports
	CC=aarch64-linux-gnu-gcc
	A=$OUT/asound
	mkdir -p "$A"
	for bin in "$FIREFOX_BIN" "$FIREFOX_DIR/libxul.so" "$FIREFOX_DIR/libmozsqlite3.so"; do
		[ -e "$bin" ] && aarch64-linux-gnu-readelf --dyn-syms -W "$bin" 2>/dev/null
	done | awk '$7 == "UND" && $8 ~ /^snd_/ { sub(/ \([0-9]+\)$/, ""); print $8 }' | sort -u >"$A/imports"
	# Always include all ALSA symbols Firefox's cubeb_alsa loads via dlopen/dlsym
	cat >>"$A/imports" <<'EOF'
snd_config@ALSA_0.9
snd_config_add@ALSA_0.9
snd_config_copy@ALSA_0.9
snd_config_delete@ALSA_0.9
snd_config_get_id@ALSA_0.9
snd_config_get_string@ALSA_0.9
snd_config_imake_integer@ALSA_0.9
snd_config_search@ALSA_0.9
snd_config_search_definition@ALSA_0.9
snd_lib_error_set_handler@ALSA_0.9
snd_pcm_avail_update@ALSA_0.9
snd_pcm_close@ALSA_0.9
snd_pcm_delay@ALSA_0.9
snd_pcm_drain@ALSA_0.9
snd_pcm_drop@ALSA_0.9
snd_pcm_frames_to_bytes@ALSA_0.9
snd_pcm_get_params@ALSA_0.9
snd_pcm_hw_params@ALSA_0.9
snd_pcm_hw_params_any@ALSA_0.9
snd_pcm_hw_params_free@ALSA_0.9
snd_pcm_hw_params_get_channels_max@ALSA_0.9
snd_pcm_hw_params_get_rate@ALSA_0.9
snd_pcm_hw_params_malloc@ALSA_0.9
snd_pcm_hw_params_set_access@ALSA_0.9
snd_pcm_hw_params_set_channels@ALSA_0.9
snd_pcm_hw_params_set_format@ALSA_0.9
snd_pcm_hw_params_set_rate_near@ALSA_0.9
snd_pcm_hw_params_sizeof@ALSA_0.9
snd_pcm_nonblock@ALSA_0.9
snd_pcm_open@ALSA_0.9
snd_pcm_open_lconf@ALSA_0.9
snd_pcm_pause@ALSA_0.9
snd_pcm_poll_descriptors@ALSA_0.9
snd_pcm_poll_descriptors_count@ALSA_0.9
snd_pcm_poll_descriptors_revents@ALSA_0.9
snd_pcm_prepare@ALSA_0.9
snd_pcm_readi@ALSA_0.9
snd_pcm_recover@ALSA_0.9
snd_pcm_set_params@ALSA_0.9
snd_pcm_start@ALSA_0.9
snd_pcm_state@ALSA_0.9
snd_pcm_writei@ALSA_0.9
snd_strerror@ALSA_0.9
EOF
	sort -u -o "$A/imports" "$A/imports"
	echo 'GX_THUNK(gx_audio_stream_open) GX_THUNK(gx_audio_stream_write) GX_THUNK(gx_audio_stream_queued)
GX_THUNK(gx_audio_stream_drop) GX_THUNK(gx_audio_stream_close)' | tr ' ' '\n' >"$A/host.list"
	$CC -O2 -g -Wall -fPIC -c "$SRC/guest/asound.c" -o "$A/asound.o" || exit 1
	$CC -O2 -g -Wall -fPIC -DGX_LIST="\"$A/host.list\"" -c "$SRC/guest/hostlib.c" -o "$A/host.o" || exit 1
	aarch64-linux-gnu-nm --defined-only "$A/asound.o" | awk '{ print $3 }' >"$A/have"
	sed 's/@.*//' "$A/imports" | grep -vxFf "$A/have" | awk '
		/_sizeof$/ { print "unsigned long " $0 "(void) { return 64; }"; next }
		/_open$/   { print "long " $0 "(void) { return -2; }"; next }
		           { print "long " $0 "(void) { return -38; }" }' >"$A/rest.c"
	awk -F@ '{ v = $2 == "" ? "ALSA_0.9" : $2; names[v] = names[v] " " $1 ";" }
		END { for (v in names) print v " { global:" names[v] (v == "ALSA_0.9" ? " local: *;" : "") " };" }' \
		"$A/imports" >"$A/versions"
	$CC -shared -Wl,-soname,libasound.so.2 -Wl,--version-script="$A/versions" \
		"$A/asound.o" "$A/host.o" "$A/rest.c" -o "$ROOT/lib/libasound.so.2" || exit 1
	ln -sf libasound.so.2 "$ROOT/lib/libasound.so"

	# Build gx's GTK3 file picker shim (libgxfilepicker.so) for Switch SD card uploads
	F=$OUT/filepicker
	mkdir -p "$F"
	printf 'GX_THUNK(gx_file_pick_open)\nGX_THUNK(gx_file_pick_poll)\n' >"$F/host.list"
	$CC -O2 -g -Wall -fPIC -c "$SRC/guest/filepicker.c" -o "$F/filepicker.o" || exit 1
	$CC -O2 -g -Wall -fPIC -DGX_LIST="\"$F/host.list\"" -c "$SRC/guest/hostlib.c" -o "$F/host.o" || exit 1
	$CC -shared -Wl,-soname,libgxfilepicker.so "$F/filepicker.o" "$F/host.o" -ldl -o "$ROOT/lib/libgxfilepicker.so" || exit 1

	cp -rL /usr/share/fonts/truetype "$ROOT/usr/share/fonts/" || exit 1
	cp -rL /etc/fonts "$ROOT/etc/" || exit 1
	cp -L /etc/ssl/certs/ca-certificates.crt "$ROOT/etc/ssl/certs/" || exit 1
	echo "root:x:0:0:root:/root:/bin/sh" >"$ROOT/etc/passwd"
	echo "root:x:0:" >"$ROOT/etc/group"
	cat >"$ROOT/etc/hosts" <<'EOF'
127.0.0.1 localhost
# Zero-CPU ad/tracker blocker to speed up desktop pages & save Switch threads/sockets
0.0.0.0 doubleclick.net g.doubleclick.net ad.doubleclick.net googleads.g.doubleclick.net securepubads.g.doubleclick.net stats.g.doubleclick.net
0.0.0.0 googlesyndication.com pagead2.googlesyndication.com tpc.googlesyndication.com
0.0.0.0 googleadservices.com www.googleadservices.com adservice.google.com
0.0.0.0 googletagmanager.com www.googletagmanager.com googletagservices.com www.googletagservices.com
0.0.0.0 google-analytics.com www.google-analytics.com ssl.google-analytics.com
0.0.0.0 dmads.dailymotion.com ads.youtube.com
0.0.0.0 connect.facebook.net an.facebook.com pixel.facebook.com
0.0.0.0 cdn.taboola.com trc.taboola.com widgets.outbrain.com log.outbrain.com
0.0.0.0 static.criteo.net gum.criteo.com bid.g.doubleclick.net
0.0.0.0 c.amazon-adsystem.com aax.amazon-adsystem.com z-na.amazon-adsystem.com
0.0.0.0 ads.pubmatic.com hbopenbid.pubmatic.com fastlane.rubiconproject.com
0.0.0.0 ib.adnxs.com acdn.adnxs.com as-sec.casalemedia.com
0.0.0.0 sb.scorecardresearch.com pixel.quantserve.com static.hotjar.com script.hotjar.com
0.0.0.0 z.moatads.com px.moatads.com bam.nr-data.net js-agent.newrelic.com
0.0.0.0 browser.sentry-cdn.com o0.ingest.sentry.io
EOF
	echo "hosts: files dns" >"$ROOT/etc/nsswitch.conf"
	echo "nameserver 10.0.2.3" >"$ROOT/etc/resolv.conf"
	echo "0123456789abcdef0123456789abcdef" >"$ROOT/etc/machine-id"
	if [ -d /usr/share/X11/xkb ]; then
		mkdir -p "$ROOT/usr/share/X11"
		cp -rL /usr/share/X11/xkb "$ROOT/usr/share/X11/" || exit 1
	fi
	if command -v xkbcli >/dev/null; then
		xkbcli compile-keymap --layout us >"$ROOT/usr/share/gx/keymap.xkb" || exit 1
	fi
	cat >"$ROOT/usr/share/gx/page.html" <<'EOF'
<!doctype html><html><head><title>Firefox2Switch Test</title>
<style>body{background:#1C1B22;color:#FBFBFE;font:36px sans-serif;padding:40px}
.box{width:380px;height:110px;background:linear-gradient(90deg,#FF7139,#9059FF);border-radius:18px;margin:20px 0}</style></head>
<body><h1>Firefox2Switch (Gecko Native)</h1><div class="box"></div><p id="js"></p>
<script>document.getElementById("js").textContent = "SpiderMonkey JS OK: " + navigator.userAgent;</script>
</body></html>
EOF

	size=$(( $(du -sm "$ROOT" | cut -f1) * 21 / 20 + 24 ))
	rm -f "$IMAGE"
	mke2fs -q -t ext4 -O ^has_journal -d "$ROOT" "$IMAGE" "${size}M" || exit 1
	echo "$IMAGE: ${size} MB"

	# Empty profile image packed for Switch first-run unpacking
	rm -f "$OUT/profile.ext4" "$OUT/profile.ext4.gz"
	mke2fs -q -t ext4 -L profile "$OUT/profile.ext4" 256M || exit 1
	gzip -9 -k "$OUT/profile.ext4" || exit 1

	# Command line for build-nx.sh / host_nx.c
	echo "-A$FULL_ADDRESS -e HOME=/root -e GDK_BACKEND=wayland -e MOZ_ENABLE_WAYLAND=1 -e MOZ_FORCE_DISABLE_E10S=1 -e MOZ_DISABLE_CONTENT_SANDBOX=1 -e MOZ_DISABLE_GMP_SANDBOX=1 -e MOZ_DISABLE_RDD_SANDBOX=1 -e MOZ_DISABLE_SOCKET_PROCESS_SANDBOX=1 -e MOZ_DISABLE_UTILITY_SANDBOX=1 -e STYLO_THREADS=1 -e GIO_USE_VFS=local -e GSETTINGS_BACKEND=memory -e LD_PRELOAD=/lib/libgxfilepicker.so -e LD_LIBRARY_PATH=/usr/lib/firefox-esr:/lib /usr/lib/firefox-esr/firefox-esr $FULL_FLAGS" >"$OUT/firefox-full.cmd"
fi

[ -z "${NO_TESTS:-}" ] || exit 0

if [ "${1:-}" = full ]; then
	shift
	rm -rf "$OUT/firefox-frames"
	mkdir -p "$OUT/firefox-frames"
	export GX_FRAMES=$OUT/firefox-frames GX_INPUT=${GX_INPUT:-}
	[ -z "${GX_FRESH:-}" ] || rm -f "$OUT/profile-pc.ext4"
	[ -e "$OUT/profile-pc.ext4" ] || cp "$OUT/profile.ext4" "$OUT/profile-pc.ext4" || exit 1
	exec timeout ${GX_TIMEOUT:-120} $QEMU "$OUT/gx" ${GX_TRACE:+-t} -n -w -b -A $FULL_ADDRESS \
		-p "$OUT/profile-pc.ext4" \
		-e HOME=/root -e XDG_RUNTIME_DIR=/run -e WAYLAND_DISPLAY=wayland-0 \
		-e GDK_BACKEND=wayland -e MOZ_ENABLE_WAYLAND=1 -e MOZ_FORCE_DISABLE_E10S=1 \
		-e MOZ_DISABLE_CONTENT_SANDBOX=1 -e MOZ_DISABLE_GMP_SANDBOX=1 \
		-e MOZ_DISABLE_RDD_SANDBOX=1 -e MOZ_DISABLE_SOCKET_PROCESS_SANDBOX=1 \
		-e MOZ_DISABLE_UTILITY_SANDBOX=1 \
		-e LD_LIBRARY_PATH=/usr/lib/firefox-esr:/lib \
		"$IMAGE" \
		/usr/lib/firefox-esr/firefox-esr $FULL_FLAGS \
		"${@:-file:///usr/share/gx/page.html}"
fi
