#!/bin/sh
# Shared staged-package smoke checks (xmms-classic-9bj.8.6).
# Usage:
#   package-smoke.sh [--launcher PATH] [--version VERSION] [--checks LIST] STAGE
#   package-smoke.sh removal [--keep PATH] STAGE -- COMMAND [ARG...]
set -u

script_dir=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P) || exit 1
repo_root=$(CDPATH='' cd -- "$script_dir/.." && pwd -P) || exit 1
failures=0

ok()
{
	echo "ok - $1"
}

not_ok()
{
	echo "not ok - $1" >&2
	failures=$((failures + 1))
}

die()
{
	echo "package-smoke: error: $*" >&2
	exit 2
}

usage()
{
	cat >&2 <<'EOF'
usage:
  tools/package-smoke.sh [--launcher PATH] [--version VERSION]
                          [--checks playback,discovery,helpers,skin,cvr-default,ffaudio,eq,legacy-plugin] STAGE
  tools/package-smoke.sh removal [--keep PATH] STAGE -- COMMAND [ARG...]

STAGE is a staged package root (for example an extracted DEB, AppImage or
Snap). The smoke checks use isolated HOME/TMPDIR directories and never touch
the caller's XMMS settings. removal snapshots STAGE before COMMAND runs, then
verifies staged files were removed while PATH was preserved.
EOF
	exit 2
}

write_byte()
{
	# shellcheck disable=SC2059
	printf "\\$(printf '%03o' "$1")" >> "$2"
}

write_le16()
{
	_v=$1
	_f=$2
	write_byte "$((_v & 255))" "$_f"
	write_byte "$(((_v >> 8) & 255))" "$_f"
}

write_le32()
{
	_v=$1
	_f=$2
	write_byte "$((_v & 255))" "$_f"
	write_byte "$(((_v >> 8) & 255))" "$_f"
	write_byte "$(((_v >> 16) & 255))" "$_f"
	write_byte "$(((_v >> 24) & 255))" "$_f"
}

write_wav_fixture()
{
	_wav=$1
	_data_bytes=80000
	: > "$_wav"
	printf 'RIFF' >> "$_wav"
	write_le32 "$((36 + _data_bytes))" "$_wav"
	printf 'WAVEfmt ' >> "$_wav"
	write_le32 16 "$_wav"
	write_le16 1 "$_wav"
	write_le16 1 "$_wav"
	write_le32 8000 "$_wav"
	write_le32 8000 "$_wav"
	write_le16 1 "$_wav"
	write_le16 8 "$_wav"
	printf 'data' >> "$_wav"
	write_le32 "$_data_bytes" "$_wav"
	dd if=/dev/zero bs="$_data_bytes" count=1 2>/dev/null |
		LC_ALL=C tr '\000' '\177' >> "$_wav"
}

write_wsz_fixture()
{
	_wsz=$1
	{
		printf '\120\113\003\004\024\000\000\000\000\000\000\000\041\000\125\344'
		printf '\337\255\007\000\000\000\007\000\000\000\010\000\000\000\155\141'
		printf '\151\156\056\142\155\160\156\157\164\142\155\160\012\120\113\001'
		printf '\002\024\000\024\000\000\000\000\000\000\000\041\000\125\344\337'
		printf '\255\007\000\000\000\007\000\000\000\010\000\000\000\000\000\000'
		printf '\000\000\000\000\000\000\000\000\000\000\000\155\141\151\156\056'
		printf '\142\155\160\120\113\005\006\000\000\000\000\001\000\001\000\066'
		printf '\000\000\000\055\000\000\000\000\000'
	} > "$_wsz"
}

resolve_command()
{
	case $1 in
		*/*)
			_dir=$(CDPATH='' cd -- "$(dirname "$1")" && pwd -P) || return 1
			printf '%s/%s\n' "$_dir" "$(basename "$1")"
			;;
		*)
			printf '%s\n' "$1"
			;;
	esac
}

run_with_display()
{
	if command -v xvfb-run >/dev/null 2>&1; then
		( unset WAYLAND_DISPLAY; exec xvfb-run -a "$@" )
	elif [ -n "${DISPLAY:-}" ]; then
		( unset WAYLAND_DISPLAY; exec "$@" )
	else
		return 125
	fi
}

write_alsa_null_config()
{
	cat > "$1" <<'EOF'
pcm.!default {
	type null
}
ctl.!default {
	type null
}
EOF
}

write_alsa_capture_config()
{
	_alsa=$1
	_pcm_file=$2
	cat > "$_alsa" <<EOF
pcm.!default {
	type file
	file "$_pcm_file"
	format "raw"
	slave.pcm {
		type null
	}
}
ctl.!default {
	type null
}
EOF
}

pcm_ready()
{
	_pcm_file=$1
	_pcm_min=$2
	[ -s "$_pcm_file" ] || return 1
	_pcm_size=$(wc -c < "$_pcm_file" | tr -d ' ')
	[ "$_pcm_size" -ge "$_pcm_min" ] || return 1
	LC_ALL=C od -v -An -tx1 "$_pcm_file" |
		tr -d ' 0\n' | grep -q .
}

check_requested()
{
	case ",$checks," in
		*",$1,"*) return 0 ;;
		*) return 1 ;;
	esac
}

check_playback()
{
	_log=$tmp/playback.log
	_wav=$tmp/playback-fixture.wav
	mkdir -p "$tmp/home/.xmms"
	cat > "$tmp/home/.xmms/config" <<'EOF'
[coverviewerxp]
coverviewerxp_default_applied=TRUE
EOF
	write_wav_fixture "$_wav"
	_secs=${XMMS_SMOKE_PLAYBACK_SECS:-2}
	case $_secs in
		''|*[!0-9]*)
			not_ok "playback: XMMS_SMOKE_PLAYBACK_SECS must be a positive integer"
			return
			;;
	esac
	[ "$_secs" -gt 0 ] || _secs=1
	_pcm=$tmp/playback-pcm.raw
	_alsa_config=$tmp/alsa-null.conf
	write_alsa_capture_config "$_alsa_config" "$_pcm"
	_rc=0
	if command -v xvfb-run >/dev/null 2>&1; then
		(
			unset WAYLAND_DISPLAY
			ALSA_CONFIG_PATH=$_alsa_config \
				timeout -k 2 "$((_secs + 10))" xvfb-run -a \
				timeout -k 2 "$_secs" \
				"$launcher" "$_wav" >"$_log" 2>&1
		) || _rc=$?
	elif [ -n "${DISPLAY:-}" ]; then
		(
			unset WAYLAND_DISPLAY
			ALSA_CONFIG_PATH=$_alsa_config \
				timeout -k 2 "$_secs" \
				"$launcher" "$_wav" >"$_log" 2>&1
		) || _rc=$?
	else
		not_ok "playback: xvfb-run is unavailable and DISPLAY is unset"
		return
	fi
	if [ "$_rc" -eq 124 ]; then
		if pcm_ready "$_pcm" 64; then
			ok "playback: staged launcher decoded the WAV fixture and wrote PCM"
		else
			not_ok "playback: launcher stayed alive but wrote no decoded PCM output"
			if [ -s "$_log" ]; then
				sed -n '1,20p' "$_log" >&2
			fi
		fi
	else
		not_ok "playback: staged launcher exited $_rc before the smoke window"
		if [ -s "$_log" ]; then
			sed -n '1,20p' "$_log" >&2
		fi
	fi
}

check_skin()
{
	_skin=$tmp/XMMS-skin-fixture.wsz
	_skin_home=$tmp/skin-home
	_skin_tmp=$tmp/skin-tmp
	_skin_runtime=$tmp/skin-runtime
	_skin_log=$tmp/skin.log
	_secs=${XMMS_SMOKE_SKIN_SECS:-2}
	case $_secs in
		''|*[!0-9]*)
			not_ok "skin: XMMS_SMOKE_SKIN_SECS must be a positive integer"
			return
			;;
	esac
	[ "$_secs" -gt 0 ] || _secs=1
	write_wsz_fixture "$_skin"
	mkdir -p -m 700 "$_skin_home/.xmms" "$_skin_tmp" "$_skin_runtime"
	if [ -x "$stage/usr/bin/unzip" ] &&
		! "$stage/usr/bin/unzip" -tqq "$_skin" >/dev/null 2>&1; then
		not_ok "skin: staged unzip cannot extract the .wsz fixture"
		return
	fi
	cat > "$_skin_home/.xmms/config" <<EOF
[xmms]
skin=$_skin
player_visible=TRUE
playlist_visible=FALSE
equalizer_visible=FALSE
skin_autoscale=FALSE
[coverviewerxp]
coverviewerxp_default_applied=TRUE
EOF
	case $PATH in
		"$stage/usr/bin:"*) _skin_path=$PATH ;;
		*) _skin_path="$stage/usr/bin:$PATH" ;;
	esac
	_rc=0
	if [ -n "${DISPLAY:-}" ]; then
		timeout -k 2 "$_secs" env HOME="$_skin_home" TMPDIR="$_skin_tmp" \
			XDG_RUNTIME_DIR="$_skin_runtime" XMMS_USER_DIR="$_skin_home/.xmms" \
			PATH="$_skin_path" "$launcher" >"$_skin_log" 2>&1 || _rc=$?
	elif command -v xvfb-run >/dev/null 2>&1; then
		timeout -k 2 "$((_secs + 10))" xvfb-run --auto-servernum \
			timeout -k 2 "$_secs" env HOME="$_skin_home" \
			TMPDIR="$_skin_tmp" XDG_RUNTIME_DIR="$_skin_runtime" \
			XMMS_USER_DIR="$_skin_home/.xmms" PATH="$_skin_path" \
			"$launcher" >"$_skin_log" 2>&1 || _rc=$?
	else
		not_ok "skin: no DISPLAY and xvfb-run is unavailable"
		return
	fi
	if [ "$_rc" -eq 124 ]; then
		if grep -q 'read_bmp' "$_skin_log"; then
			ok "skin: zipped .wsz skin extracted and loaded"
		else
			not_ok "skin: launcher did not load the zipped .wsz skin"
			sed -n '1,20p' "$_skin_log" >&2
		fi
	else
		not_ok "skin: staged launcher exited $_rc before the smoke window"
		if [ -s "$_skin_log" ]; then
			sed -n '1,20p' "$_skin_log" >&2
		fi
	fi
}

check_discovery()
{
	_missing=
	if [ -n "$plugin_dir" ] && [ -d "$plugin_dir" ]; then
		for _rel in Input/libffaudio.so Output/libALSA.so \
			Effect/libecho.so General/libcoverviewerxp.so \
			Visualization/libsanalyzer.so \
			VisClient/libopengl_spectrum_vis.so; do
			if [ ! -f "$plugin_dir/$_rel" ]; then
				_missing="${_missing:+$_missing }plugin:$_rel"
			fi
		done
	else
		_missing="plugin-directory"
	fi
	for _asset in empty_cover.jpg lyrics_yes.png lyrics_no.png; do
		if [ ! -f "$data_dir/coverviewerxp/$_asset" ]; then
			_missing="${_missing:+$_missing }data:coverviewerxp/$_asset"
		fi
	done
	_lib_found=0
	for _lib in "$stage/usr/lib"/libxmms.so.1* \
		"$stage/usr/lib"/*/libxmms.so.1*; do
		if [ -e "$_lib" ]; then
			_lib_found=1
			break
		fi
	done
	if [ "$_lib_found" -ne 1 ]; then
		_missing="${_missing:+$_missing }library:libxmms.so.1"
	fi
	_locale_found=0
	for _mo in "$stage/usr/share/locale"/*/LC_MESSAGES/xmms.mo; do
		if [ -e "$_mo" ]; then
			_locale_found=1
			break
		fi
	done
	if [ "$_locale_found" -ne 1 ]; then
		_missing="${_missing:+$_missing }locale:xmms.mo"
	fi
	if [ -n "$_missing" ]; then
		not_ok "discovery: missing staged paths:$_missing"
	else
		ok "discovery: staged plugins, library, data, and locale layout resolved"
	fi
}

check_helpers()
{
	_helpers_fail=0
	_out=$tmp/helper-version.out
	_err=$tmp/helper-version.err
	if "$launcher" --version >"$_out" 2>"$_err"; then
		_version_out=$(tr -d '\r' < "$_out")
		if [ "$_version_out" != "xmms-classic $version" ]; then
			not_ok "helpers: launcher --version printed '$_version_out', expected 'xmms-classic $version'"
			_helpers_fail=1
		fi
	else
		not_ok "helpers: launcher --version failed"
		_helpers_fail=1
	fi

	if [ -x "$stage/usr/bin/wmxmms" ]; then
		_rc=0
		_wmx_out=$(run_with_display "$stage/usr/bin/wmxmms" --version 2>/dev/null) || _rc=$?
		if [ "$_rc" -ne 0 ] ||
			! printf '%s\n' "$_wmx_out" | tr -d '\r' |
			grep -Fxq "wmxmms $version"; then
			not_ok "helpers: wmxmms --version failed or reported '$_wmx_out'"
			_helpers_fail=1
		fi
	else
		not_ok "helpers: staged usr/bin/wmxmms is missing or not executable"
		_helpers_fail=1
	fi

	for _helper in xmms-prefs xmms-vis; do
		if [ -x "$stage/usr/bin/$_helper" ]; then
			_rc=0
			run_with_display "$stage/usr/bin/$_helper" --help >/dev/null 2>&1 ||
				_rc=$?
			if [ "$_rc" -ne 0 ]; then
				not_ok "helpers: $_helper --help exited $_rc"
				_helpers_fail=1
			fi
		else
			not_ok "helpers: staged usr/bin/$_helper is missing or not executable"
			_helpers_fail=1
		fi
	done

	if [ -x "$stage/usr/bin/xmms-config" ]; then
		_rc=0
		_config_out=$("$stage/usr/bin/xmms-config" --version 2>/dev/null) || _rc=$?
		if [ "$_rc" -ne 0 ] || [ "$_config_out" != "$version" ]; then
			not_ok "helpers: xmms-config --version failed or reported '$_config_out'"
			_helpers_fail=1
		fi
	fi

	if [ "$_helpers_fail" -eq 0 ]; then
		ok "helpers: staged binaries launch and report version $version"
	fi
}

check_cvr_default()
{
	_cvr_inner=$tmp/cvr-session.sh
	cat > "$_cvr_inner" <<'EOF'
#!/bin/sh
scenario=$1
base=$2
launcher=$3
alsa_cfg=$4

mkdir -p "$base/home" "$base/tmp" "$base/runtime" "$base/snap/.xmms"
udir="$base/snap/.xmms"
cfg="$udir/config"
PATH="$(dirname "$launcher"):$PATH"
export PATH HOME="$base/home" TMPDIR="$base/tmp" XDG_RUNTIME_DIR="$base/runtime"
export XMMS_USER_DIR="$udir" SNAP_USER_COMMON="$base/snap"
export SNAP_INSTANCE_NAME="xmms-pkg-smoke-$$-$scenario"
export ALSA_CONFIG_PATH="$alsa_cfg"
export GSK_RENDERER=cairo

stop_player()
{
	"$launcher" -n 0 -q >/dev/null 2>&1 || true
	sleep 1
	kill "$pid" 2>/dev/null || true
	sleep 0.2
	kill -9 "$pid" 2>/dev/null || true
	wait "$pid" 2>/dev/null || true
}

"$launcher" > "$base/player.log" 2>&1 &
pid=$!

if [ "$scenario" = disabled ]; then
	sleep 4
else
	i=0
	while [ "$i" -lt 50 ]; do
		if ! kill -0 "$pid" 2>/dev/null; then
			echo "cvr-session: player exited before startup settled" >&2
			wait "$pid" 2>/dev/null || true
			exit 1
		fi
		if [ "$scenario" = fresh ]; then
			if [ -f "$cfg" ] && grep -qx 'window_width=275' "$cfg" &&
				grep -qx 'window_height=232' "$cfg" &&
				grep -qx 'coverviewerxp_default_applied=TRUE' "$cfg"; then
				break
			fi
		elif [ -f "$cfg" ] &&
			grep -qx 'coverviewerxp_default_applied=TRUE' "$cfg" &&
			grep '^enabled_gplugins=' "$cfg" | grep -q 'libcoverviewerxp.so'; then
			break
		fi
		i=$((i + 1))
		sleep 0.2
	done
fi

settled=1
if [ "$scenario" = fresh ]; then
	if ! grep -qx 'window_width=275' "$cfg" 2>/dev/null ||
		! grep -qx 'window_height=232' "$cfg" 2>/dev/null ||
		! grep -qx 'coverviewerxp_default_applied=TRUE' "$cfg" 2>/dev/null; then
		settled=0
	fi
elif [ "$scenario" = upgrade ]; then
	if ! grep -qx 'coverviewerxp_default_applied=TRUE' "$cfg" 2>/dev/null ||
		! sed -n 's/^enabled_gplugins=//p' "$cfg" |
			grep -q 'libcoverviewerxp.so'; then
		settled=0
	fi
fi
if [ "$settled" -eq 1 ] && command -v xwininfo >/dev/null 2>&1 &&
	[ -n "${DISPLAY:-}" ]; then
	if [ "$scenario" = disabled ]; then
		if xwininfo -root -tree 2>/dev/null | grep -q '"CoverViewerXP"'; then
			echo "cvr-session: CoverViewerXP window reappeared after disable" >&2
			stop_player
			exit 1
		fi
	else
		win_ok=1
		j=0
		while [ "$j" -lt 25 ]; do
			if xwininfo -root -tree 2>/dev/null | grep -q '"CoverViewerXP"'; then
				win_ok=0
				break
			fi
			j=$((j + 1))
			sleep 0.2
		done
		if [ "$win_ok" -ne 0 ]; then
			echo "cvr-session: CoverViewerXP window not found on $scenario launch" >&2
			stop_player
			exit 1
		fi
	fi
fi

stop_player

if [ "$settled" -ne 1 ]; then
	echo "cvr-session: $scenario startup state did not settle before timeout" >&2
	exit 1
fi
if ! grep -qx 'coverviewerxp_default_applied=TRUE' "$cfg" 2>/dev/null; then
	echo "cvr-session: coverviewerxp_default_applied=TRUE missing from $cfg" >&2
	exit 1
fi
_line=$(sed -n 's/^enabled_gplugins=//p' "$cfg" | tail -n 1)
case ",$_line," in
	*,libcoverviewerxp.so,*)
		if [ "$scenario" = disabled ]; then
			echo "cvr-session: CoverViewerXP still enabled after disable" >&2
			exit 1
		fi
		;;
	*)
		if [ "$scenario" != disabled ]; then
			echo "cvr-session: libcoverviewerxp.so missing from enabled_gplugins" >&2
			exit 1
		fi
		;;
esac
if [ "$scenario" = fresh ]; then
	if ! grep -qx 'window_width=275' "$cfg" ||
		! grep -qx 'window_height=232' "$cfg"; then
		echo "cvr-session: fresh CVR size is not 275x232 skin units" >&2
		exit 1
	fi
fi
exit 0
EOF

	_alsa_cfg=$tmp/cvr-alsa.conf
	write_alsa_null_config "$_alsa_cfg"

	_fresh=$tmp/cvr-fresh
	if run_with_display /bin/sh "$_cvr_inner" fresh "$_fresh" \
		"$launcher" "$_alsa_cfg" > "$tmp/cvr-fresh.out" 2> "$tmp/cvr-fresh.err"; then
		ok "cvr-default: fresh launch enables CoverViewerXP in the 275x232 Default layout"
	else
		not_ok "cvr-default: fresh launch did not enable and place CoverViewerXP"
		sed -n '1,20p' "$tmp/cvr-fresh.err" >&2
		sed -n '1,20p' "$_fresh/player.log" 2>/dev/null >&2 || true
	fi

	_upgrade=$tmp/cvr-upgrade
	mkdir -p "$_upgrade/snap/.xmms"
	cat > "$_upgrade/snap/.xmms/config" <<'EOF'
[xmms]
playlist_width=550
playlist_height=232
EOF
	if run_with_display /bin/sh "$_cvr_inner" upgrade "$_upgrade" \
		"$launcher" "$_alsa_cfg" > "$tmp/cvr-upgrade.out" 2> "$tmp/cvr-upgrade.err"; then
		ok "cvr-default: legacy config enables CoverViewerXP once and records the marker"
	else
		not_ok "cvr-default: legacy upgrade did not enable CoverViewerXP once"
		sed -n '1,20p' "$tmp/cvr-upgrade.err" >&2
		sed -n '1,20p' "$_upgrade/player.log" 2>/dev/null >&2 || true
		return
	fi

	sed '/^enabled_gplugins=/d' "$_upgrade/snap/.xmms/config" \
		> "$_upgrade/snap/.xmms/config.new" &&
		mv "$_upgrade/snap/.xmms/config.new" "$_upgrade/snap/.xmms/config"
	if run_with_display /bin/sh "$_cvr_inner" disabled "$_upgrade" \
		"$launcher" "$_alsa_cfg" > "$tmp/cvr-disabled.out" 2> "$tmp/cvr-disabled.err"; then
		ok "cvr-default: disabling after migration stays disabled on later launches"
	else
		not_ok "cvr-default: disabled CoverViewerXP reappeared after migration marker"
		sed -n '1,20p' "$tmp/cvr-disabled.err" >&2
		sed -n '1,20p' "$_upgrade/player.log" 2>/dev/null >&2 || true
	fi
}

dynamic_symbols()
{
	readelf --dyn-syms --wide "$1" 2>/dev/null |
		awk '$7 != "UND" && ($4 == "FUNC" || $4 == "OBJECT" || $4 == "NOTYPE") &&
			($5 == "GLOBAL" || $5 == "WEAK") {
			n = $8;
			sub(/@.*/, "", n);
			if (n != "") print n
		}' | LC_ALL=C sort -u
}

check_ffaudio()
{
	_ff_fail=0
	if [ -z "$plugin_dir" ] || [ ! -d "$plugin_dir" ]; then
		not_ok "ffaudio: staged plugin directory is missing"
		return
	fi
	if [ -e "$plugin_dir/Input/libaac.so" ]; then
		not_ok "ffaudio: retired Input/libaac.so is present"
		_ff_fail=1
	fi
	if [ -e "$plugin_dir/Input/libwav.so" ]; then
		not_ok "ffaudio: retired Input/libwav.so is present"
		_ff_fail=1
	fi
	for _spec in \
		"Input/libffaudio.so:get_iplugin_info,get_iplugin_eq_db_v1"; do
		_rel=${_spec%%:*}
		_expected=${_spec#*:}
		_path=$plugin_dir/$_rel
		if [ ! -f "$_path" ]; then
			not_ok "ffaudio: staged $_rel is missing"
			_ff_fail=1
			continue
		fi
		_exports=$(dynamic_symbols "$_path")
		for _symbol in $(printf '%s\n' "$_expected" | tr ',' ' '); do
			if ! printf '%s\n' "$_exports" | grep -Fxq "$_symbol"; then
				not_ok "ffaudio: $_rel does not export $_symbol"
				_ff_fail=1
			fi
		done
	done
	if [ -e "$plugin_dir/Input/libvorbis.so" ]; then
		not_ok "ffaudio: retired Input/libvorbis.so is present"
		_ff_fail=1
	fi
	if [ -e "$plugin_dir/Input/libmpg123.so" ]; then
		not_ok "ffaudio: retired Input/libmpg123.so is present"
		_ff_fail=1
	fi
	if [ -f "$plugin_dir/Input/libffaudio.so" ]; then
		_dynamic=$(readelf -d "$plugin_dir/Input/libffaudio.so" 2>/dev/null || :)
		for _lib in libavformat libavcodec libavutil libswresample; do
			if ! printf '%s\n' "$_dynamic" |
				grep -Eq "NEEDED.*${_lib}\.so"; then
				not_ok "ffaudio: libffaudio.so does not link $_lib"
				_ff_fail=1
			fi
		done
		if ldd "$plugin_dir/Input/libffaudio.so" 2>&1 |
			grep -q 'not found'; then
			not_ok "ffaudio: staged libffaudio.so has unresolved shared libraries"
			_ff_fail=1
		fi
	fi
	if [ "$_ff_fail" -eq 0 ]; then
		ok "ffaudio: staged modules retain input and EQ exports with FFmpeg linked"
	fi
}

check_equalizer()
{
	_eq_inner=$tmp/eq-session.sh
	cat > "$_eq_inner" <<'EOF'
#!/bin/sh
mode=$1
base=$2
launcher=$3
alsa_cfg=$4
wav=$5
secs=$6

mkdir -p "$base/home/.xmms" "$base/tmp" "$base/runtime" \
	"$base/config" "$base/snap-common" "$base/snap-data" "$base/snap-real"
export SNAP_USER_COMMON="$base/snap-common" \
	SNAP_USER_DATA="$base/snap-data" SNAP_REAL_HOME="$base/snap-real"
if [ "$mode" = enabled ]; then
	active=TRUE
	preamp=6.0
else
	active=FALSE
	preamp=0.0
fi
cat > "$base/home/.xmms/config" <<CONFIG
[xmms]
player_visible=TRUE
playlist_visible=FALSE
equalizer_visible=FALSE
skin_autoscale=FALSE
equalizer_active=$active
equalizer_gain_format=db-v1
equalizer_preamp=$preamp
equalizer_band0=6.0
equalizer_band1=-3.0
equalizer_band2=3.0
equalizer_band3=0.0
equalizer_band4=0.0
equalizer_band5=0.0
equalizer_band6=0.0
equalizer_band7=0.0
equalizer_band8=0.0
equalizer_band9=3.0
[coverviewerxp]
coverviewerxp_default_applied=TRUE
CONFIG
rc=0
if command -v xvfb-run >/dev/null 2>&1; then
	unset WAYLAND_DISPLAY
	ALSA_CONFIG_PATH="$alsa_cfg" timeout -k 2 "$((secs + 10))" \
		xvfb-run -a timeout -k 2 "$secs" env \
		HOME="$base/home" TMPDIR="$base/tmp" \
		XDG_RUNTIME_DIR="$base/runtime" \
		XDG_CONFIG_HOME="$base/config" \
		XMMS_USER_DIR="$base/home/.xmms" \
		"$launcher" "$wav" >"$base/player.log" 2>&1 || rc=$?
elif [ -n "${DISPLAY:-}" ]; then
	unset WAYLAND_DISPLAY
	ALSA_CONFIG_PATH="$alsa_cfg" timeout -k 2 "$secs" env \
		HOME="$base/home" TMPDIR="$base/tmp" \
		XDG_RUNTIME_DIR="$base/runtime" \
		XDG_CONFIG_HOME="$base/config" \
		XMMS_USER_DIR="$base/home/.xmms" \
		"$launcher" "$wav" >"$base/player.log" 2>&1 || rc=$?
else
	exit 125
fi
if [ "$rc" -eq 124 ]; then
	exit 0
fi
echo "eq-session: player exited $rc before the smoke window" >&2
exit 1
EOF

	_wav=$tmp/eq-fixture.wav
	write_wav_fixture "$_wav"
	_secs=${XMMS_SMOKE_PLAYBACK_SECS:-2}
	_eq_fail=0
	for _mode in bypassed enabled; do
		_base=$tmp/eq-$_mode
		mkdir -p "$_base"
		_alsa_cfg=$_base/alsa.conf
		_pcm=$_base/pcm.raw
		write_alsa_capture_config "$_alsa_cfg" "$_pcm"
		_rc=0
		/bin/sh "$_eq_inner" "$_mode" "$_base" "$launcher" \
			"$_alsa_cfg" "$_wav" "$_secs" \
			>"$tmp/eq-$_mode.out" 2>&1 || _rc=$?
		if [ "$_rc" -ne 0 ]; then
			not_ok "eq: $_mode playback did not stay alive (exit $_rc)"
			sed -n '1,20p' "$_base/player.log" 2>/dev/null >&2 || :
			_eq_fail=1
		elif ! pcm_ready "$_pcm" 64; then
			not_ok "eq: $_mode playback wrote no decoded PCM output"
			sed -n '1,20p' "$_base/player.log" 2>/dev/null >&2 || :
			_eq_fail=1
		fi
	done
	if [ "$_eq_fail" -eq 0 ]; then
		if cmp -s "$tmp/eq-bypassed/pcm.raw" "$tmp/eq-enabled/pcm.raw"; then
			not_ok "eq: enabled and bypassed modes produced identical PCM output"
		else
			ok "eq: staged launcher decoded WAV and changed PCM with the equalizer"
		fi
	fi
}

check_legacy_plugin()
{
	_fixture=$repo_root/docs/inventory/legacy-plugin/libtonegen.zip
	if [ ! -f "$_fixture" ]; then
		not_ok "legacy-plugin: repository legacy fixture is missing"
		return
	fi
	if [ -z "$plugin_dir" ] || [ ! -d "$plugin_dir" ]; then
		not_ok "legacy-plugin: staged plugin directory is missing"
		return
	fi
	_unzip=
	if [ -x "$stage/usr/bin/unzip" ]; then
		_unzip=$stage/usr/bin/unzip
	elif command -v unzip >/dev/null 2>&1; then
		_unzip=$(command -v unzip)
	else
		not_ok "legacy-plugin: unzip is unavailable to extract the legacy fixture"
		return
	fi
	_legacy_home=$tmp/legacy-home
	_legacy_plugins=$_legacy_home/plugins
	_legacy_tmp=$tmp/legacy-tmp
	_legacy_runtime=$_legacy_home/runtime
	_legacy_log=$tmp/legacy-player.log
	mkdir -p -m 700 "$_legacy_home" "$_legacy_tmp" "$_legacy_runtime" \
		"$_legacy_home/common" "$_legacy_home/data" \
		"$_legacy_home/real" "$_legacy_home/config"
	cp -aL "$plugin_dir" "$_legacy_plugins" ||
		{ not_ok "legacy-plugin: could not copy staged plugins"; return; }
	if ! "$_unzip" -p "$_fixture" libtonegen.so \
		> "$_legacy_plugins/Input/libtonegen.so"; then
		not_ok "legacy-plugin: could not extract libtonegen.so fixture"
		return
	fi
	if [ ! -s "$_legacy_plugins/Input/libtonegen.so" ]; then
		not_ok "legacy-plugin: extracted legacy fixture is empty"
		return
	fi
	if ! dynamic_symbols "$_legacy_plugins/Input/libtonegen.so" |
		grep -Fxq get_iplugin_info; then
		not_ok "legacy-plugin: legacy fixture does not export get_iplugin_info"
		return
	fi
	_legacy_pcm=$tmp/legacy-pcm.raw
	_alsa_cfg=$tmp/legacy-alsa.conf
	write_alsa_capture_config "$_alsa_cfg" "$_legacy_pcm"
	_secs=${XMMS_SMOKE_PLAYBACK_SECS:-2}
	_rc=0
	if command -v xvfb-run >/dev/null 2>&1; then
		(
			unset WAYLAND_DISPLAY
			ALSA_CONFIG_PATH=$_alsa_cfg \
				timeout -k 2 "$((_secs + 10))" xvfb-run -a \
				timeout -k 2 "$_secs" env \
				HOME="$_legacy_home" TMPDIR="$_legacy_tmp" \
				XDG_RUNTIME_DIR="$_legacy_runtime" \
				XDG_CONFIG_HOME="$_legacy_home/config" \
				SNAP_USER_COMMON="$_legacy_home/common" \
				SNAP_USER_DATA="$_legacy_home/data" \
				SNAP_REAL_HOME="$_legacy_home/real" \
				XMMS_USER_DIR="$_legacy_home/.xmms" \
				XMMS_PLUGIN_DIR="$_legacy_plugins" \
				"$launcher" "tone://440" >"$_legacy_log" 2>&1
		) || _rc=$?
	elif [ -n "${DISPLAY:-}" ]; then
		(
			unset WAYLAND_DISPLAY
			ALSA_CONFIG_PATH=$_alsa_cfg \
				timeout -k 2 "$_secs" env \
				HOME="$_legacy_home" TMPDIR="$_legacy_tmp" \
				XDG_RUNTIME_DIR="$_legacy_runtime" \
				XDG_CONFIG_HOME="$_legacy_home/config" \
				SNAP_USER_COMMON="$_legacy_home/common" \
				SNAP_USER_DATA="$_legacy_home/data" \
				SNAP_REAL_HOME="$_legacy_home/real" \
				XMMS_USER_DIR="$_legacy_home/.xmms" \
				XMMS_PLUGIN_DIR="$_legacy_plugins" \
				"$launcher" "tone://440" >"$_legacy_log" 2>&1
		) || _rc=$?
	else
		not_ok "legacy-plugin: xvfb-run is unavailable and DISPLAY is unset"
		return
	fi
	if [ "$_rc" -eq 124 ]; then
		if pcm_ready "$_legacy_pcm" 1024; then
			ok "legacy-plugin: tonegen initialized and wrote decoded tone PCM"
		else
			not_ok "legacy-plugin: launcher stayed alive but tonegen wrote no PCM output"
			sed -n '1,20p' "$_legacy_log" >&2
		fi
	else
		not_ok "legacy-plugin: staged launcher exited $_rc with the legacy plugin"
		sed -n '1,20p' "$_legacy_log" >&2
	fi
}

run_smoke()
{
	stage=$1
	[ -d "$stage" ] || die "stage directory not found: $stage"
	stage=$(CDPATH='' cd -- "$stage" && pwd -P) || die "cannot resolve stage directory: $stage"

	if [ -z "$version" ] && [ -f "$repo_root/VERSION" ]; then
		version=$(tr -d '\r\n' < "$repo_root/VERSION")
	fi
	[ -n "$version" ] ||
		die "--version is required (no VERSION file at $repo_root/VERSION)"

	_old_ifs=$IFS
	IFS=,
	for _check in $checks; do
		case $_check in
			playback|discovery|helpers|skin|cvr-default|ffaudio|eq|legacy-plugin) ;;
			*) IFS=$_old_ifs; die "unknown check '$_check'" ;;
		esac
	done
	IFS=$_old_ifs

	if [ -z "$launcher" ]; then
		if [ -x "$stage/AppRun" ]; then
			launcher=$stage/AppRun
		elif [ -x "$stage/bin/xmms-launcher" ]; then
			launcher=$stage/bin/xmms-launcher
		elif [ -x "$stage/usr/bin/xmms-classic" ]; then
			launcher=$stage/usr/bin/xmms-classic
		else
			die "no executable launcher found under $stage (use --launcher)"
		fi
	elif [ -x "$launcher" ]; then
		launcher=$(resolve_command "$launcher") ||
			die "cannot resolve launcher: $launcher"
	fi
	[ -x "$launcher" ] || die "launcher not executable: $launcher"

	tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-smoke.XXXXXX")
	trap 'rm -rf "$tmp"' EXIT HUP INT TERM
	mkdir -p "$tmp/home/.xmms" "$tmp/tmp" "$tmp/runtime" \
		"$tmp/home/common" "$tmp/home/data" "$tmp/home/real"
	HOME=$tmp/home
	TMPDIR=$tmp/tmp
	XDG_RUNTIME_DIR=$tmp/runtime
	XMMS_USER_DIR=$tmp/home/.xmms
	SNAP=$stage
	SNAP_USER_COMMON=$tmp/home/common
	SNAP_USER_DATA=$tmp/home/data
	SNAP_REAL_HOME=$tmp/home/real
	GTK_A11Y=${GTK_A11Y:-none}
	export HOME TMPDIR XDG_RUNTIME_DIR XMMS_USER_DIR GTK_A11Y
	export SNAP SNAP_USER_COMMON SNAP_USER_DATA SNAP_REAL_HOME
	unset XMMS_SOCKET_ABSTRACT XMMS_PLUGIN_DIR XMMS_DATA_DIR \
		XMMS_LOCALE_DIR 2>/dev/null || :

	plugin_dir=
	for _candidate in "$stage/usr/lib"/*/xmms "$stage/usr/lib/xmms"; do
		if [ -d "$_candidate" ]; then
			plugin_dir=$_candidate
			break
		fi
	done
	data_dir=$stage/usr/share/xmms
	locale_dir=$stage/usr/share/locale
	if [ -n "$plugin_dir" ]; then
		XMMS_PLUGIN_DIR=$plugin_dir
		export XMMS_PLUGIN_DIR
	fi
	if [ -d "$data_dir" ]; then
		XMMS_DATA_DIR=$data_dir
		export XMMS_DATA_DIR
	fi
	if [ -d "$locale_dir" ]; then
		XMMS_LOCALE_DIR=$locale_dir
		export XMMS_LOCALE_DIR
	fi
	for _libdir in "$stage/usr/lib/x86_64-linux-gnu" \
		"$stage/usr/lib/aarch64-linux-gnu" "$stage/usr/lib"; do
		if [ -d "$_libdir" ]; then
			LD_LIBRARY_PATH="${_libdir}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
		fi
	done
	if [ -n "${LD_LIBRARY_PATH:-}" ]; then
		export LD_LIBRARY_PATH
	fi

	if check_requested playback; then
		check_playback
	fi
	if check_requested skin; then
		check_skin
	fi
	if check_requested discovery; then
		check_discovery
	fi
	if check_requested helpers; then
		check_helpers
	fi
	if check_requested cvr-default; then
		check_cvr_default
	fi
	if check_requested ffaudio; then
		check_ffaudio
	fi
	if check_requested eq; then
		check_equalizer
	fi
	if check_requested legacy-plugin; then
		check_legacy_plugin
	fi
}

run_removal()
{
	stage=$1
	keep=$2
	shift 2
	[ -d "$stage" ] || die "stage directory not found: $stage"
	stage=$(CDPATH='' cd -- "$stage" && pwd -P) || die "cannot resolve stage directory: $stage"
	if [ -n "$keep" ]; then
		if [ -e "$keep" ] || [ -L "$keep" ]; then
			keep=$(resolve_command "$keep") ||
				die "cannot resolve preserved path: $keep"
		fi
	fi
	tmp=$(mktemp -d "${TMPDIR:-/tmp}/xmms-package-smoke.XXXXXX")
	trap 'rm -rf "$tmp"' EXIT HUP INT TERM
	snapshot=$tmp/removal-before
	find "$stage" \( -type f -o -type l \) -print | LC_ALL=C sort > "$snapshot" ||
		die "cannot snapshot stage directory: $stage"
	if [ -n "$keep" ] && [ ! -e "$keep" ] && [ ! -L "$keep" ]; then
		die "unrelated path to preserve does not exist: $keep"
	fi
	_rc=0
	XMMS_SMOKE_STAGE=$stage "$@" || _rc=$?
	if [ "$_rc" -ne 0 ]; then
		not_ok "removal: command failed with exit $_rc"
	fi
	_leftover=
	while IFS= read -r _path; do
		[ -n "$_path" ] || continue
		if [ -n "$keep" ] && [ "$_path" = "$keep" ]; then
			continue
		fi
		if [ -e "$_path" ] || [ -L "$_path" ]; then
			_leftover="${_leftover:+$_leftover }$_path"
		fi
	done < "$snapshot"
	if [ -n "$_leftover" ]; then
		not_ok "removal: staged files remain:$_leftover"
	else
		ok "removal: staged package files were removed"
	fi
	if [ -n "$keep" ]; then
		if [ -e "$keep" ] || [ -L "$keep" ]; then
			ok "removal: preserved unrelated path $keep"
		else
			not_ok "removal: unrelated path was removed: $keep"
		fi
	fi
}

mode=smoke
if [ "${1:-}" = removal ]; then
	mode=removal
	shift
fi

launcher=
version=
checks=playback,discovery,helpers,skin,cvr-default,ffaudio,eq,legacy-plugin
keep=
stage=

if [ "$mode" = removal ]; then
	while [ "$#" -gt 0 ]; do
		case $1 in
			--keep)
				[ "$#" -ge 2 ] || usage
				keep=$2
				shift 2
				;;
			--keep=*)
				keep=${1#--keep=}
				shift
				;;
			-h|--help) usage ;;
			--)
				shift
				break
				;;
			-*) usage ;;
			*)
				if [ -n "$stage" ]; then
					usage
				fi
				stage=$1
				shift
				break
				;;
		esac
	done
	[ -n "$stage" ] && [ "$#" -ge 1 ] || usage
	if [ "${1:-}" = -- ]; then
		shift
	fi
	[ "$#" -ge 1 ] || usage
	run_removal "$stage" "$keep" "$@"
else
	while [ "$#" -gt 0 ]; do
		case $1 in
			--launcher)
				[ "$#" -ge 2 ] || usage
				launcher=$2
				shift 2
				;;
			--launcher=*)
				launcher=${1#--launcher=}
				shift
				;;
			--version)
				[ "$#" -ge 2 ] || usage
				version=$2
				shift 2
				;;
			--version=*)
				version=${1#--version=}
				shift
				;;
			--checks)
				[ "$#" -ge 2 ] || usage
				checks=$2
				shift 2
				;;
			--checks=*)
				checks=${1#--checks=}
				shift
				;;
			-h|--help) usage ;;
			--)
				shift
				if [ "$#" -ne 1 ]; then
					usage
				fi
				stage=$1
				shift
				;;
			-*) usage ;;
			*)
				if [ -n "$stage" ]; then
					usage
				fi
				stage=$1
				shift
				;;
		esac
	done
	[ -n "$stage" ] || usage
	run_smoke "$stage"
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures package smoke check(s) failed" >&2
	exit 1
fi
