#!/bin/sh
# Classify a pull request's changed paths for the CI fast path and local
# check selection.
# Usage:
#   tools/classify-changes.sh [--scope|--packages|--areas|--explain] \
#     <event-name> [path...]
# Reads one changed path per line from stdin when no paths are given on
# the command line. The default output is "true" for the player/release tier
# and "false" for the docs or agent-tooling fast tier. With --scope it prints
# "docs", "agent-tooling", or "player" (the highest scope present). With
# --packages it prints true when a PR changes build, installation, packaging
# or archive inputs. With --areas it prints the affected player areas
# (window, audio, plugins, packaging, ci, build) for targeted test selection;
# unknown player paths, empty input and non-pull_request events fall back to
# all areas. With --explain it prints the scope, packages flag, areas, path
# reasons, fallback paths and deferred areas. Non-pull_request events always
# take the player tier, and an empty or blank path list stays heavy so only
# positively identified non-player changes skip the player jobs. Agent tooling
# is an explicit list of local developer and agent commands and their contract
# tests; shared CI, guard, release and packaging scripts stay on the player
# tier.
set -eu

mode=ci
case ${1:-} in
	--scope) mode=scope; shift ;;
	--packages) mode=packages; shift ;;
	--areas) mode=areas; shift ;;
	--explain) mode=explain; shift ;;
esac
event=${1:-pull_request}
if [ "$#" -gt 0 ]; then
	shift
fi

all_areas='window audio plugins packaging ci build'

if [ "$event" != "pull_request" ]; then
	case $mode in
		scope) echo player ;;
		areas) printf '%s\n' "$all_areas" ;;
		explain)
			printf 'scope: player\npackages: true\nareas: %s\n' "$all_areas"
			printf 'reason: non-pull_request: %s\n' "$event"
			printf 'deferred-areas: \n'
			;;
		*) echo true ;;
	esac
	exit 0
fi

scope=docs
saw_path=false
packaging=false
fallback=false
saw_window=false
saw_audio=false
saw_plugins=false
saw_packaging=false
saw_ci=false
saw_build=false
reasons=
fallbacks=

is_packaging()
{
	case $1 in
		packaging/* | snap/* | meson.build | */meson.build | */*/meson.build | \
			meson_options.txt | .github/workflows/*.yml | \
			tools/build-*.sh | tools/check-appimage.sh | tools/check-snap.sh | \
			tools/package*.sh | tools/source-archive.sh | tools/ci-*.sh | \
			tools/classify-changes.sh | tools/meson-test-selection.sh | \
			tests/test-source-archive.sh | tests/test-package-*.sh | \
			tests/test-dual-ci.sh | tests/test-verification-gates.sh | \
			tests/meson.build)
			return 0
			;;
	esac
	return 1
}

is_agent_tooling()
{
	case $1 in
		.opencode/* | tools/opencode/* | Justfile)
			return 0
			;;
		tools/dev-*.sh | tools/worktree-profile.sh)
			return 0
			;;
		tools/run-quality.py | tools/check-scope.sh | \
			tools/find-test-targets.py | tools/ci-wait.sh | \
			tools/test-skip-hints.py | tools/preflight*.sh | \
			tools/verification-metrics.py)
			return 0
			;;
		tests/test-dev-*.sh | tests/test-quality-tools.sh | \
			tests/test-ci-wait.sh | tests/test-verification-gates.sh | \
			tests/test-preflight*.sh | tests/test-result-report.sh | \
			tests/test-verification-metrics.sh)
			return 0
			;;
	esac
	return 1
}

is_window_path()
{
	case $1 in
		xmms/mainwin* | xmms/window* | xmms/dock* | xmms/dnd* | \
			xmms/skin* | xmms/cvr_* | xmms/cvr*.c | xmms/eq_display* | \
			xmms/bitmapfont* | xmms/bmp* | xmms/widget* | xmms/filebrowser* | \
			xmms/popup* | xmms/menu* | xmms/keyboard* | xmms/app_icon* | \
			xmms/save_dialog* | xmms/playlistwin* | xmms/playlist_window* | \
			xmms/playlist_ui* | xmms/main.c)
			return 0
			;;
		General/coverviewerxp/* | wmxmms/*)
			return 0
			;;
		tests/test-window* | tests/test-dock* | tests/test-cvr-* | \
			tests/test-coverviewerxp* | tests/test-equalizer-window* | \
			tests/test-hidpi-* | tests/test-skinnedwin* | \
			tests/test-menu-* | tests/test-popup-* | tests/test-playlist-font-scale* | \
			tests/test-filebrowser*)
			return 0
			;;
	esac
	return 1
}

is_audio_path()
{
	case $1 in
		Input/* | Output/* | tests/test-audio* | tests/test-ff* | \
			tests/test-mpg123* | tests/test-vorbis* | \
			tests/test-codec* | tests/test-input* | tests/test-output* | \
			tests/test-id3* | tests/audio-fixture*)
			return 0
			;;
	esac
	return 1
}

is_plugins_path()
{
	case $1 in
		Effect/* | Visualization/* | vis/plugins/* | General/ir/* | \
			General/joystick/* | General/song_change/* | \
			prefs/prefs_plugin* | prefs/prefplugin* | \
			xmms/plugin*.c | xmms/pluginenum* | xmms/effect.c | \
			tests/test-plugin* | tests/fixture-*-plugin.c | \
			tests/test-vis-* | tests/test-pluginenum* | \
			tests/test-outputplugin* | tests/test-prefplugin* | \
			tests/test-prefs-plugin*)
			return 0
			;;
	esac
	return 1
}

is_packaging_path()
{
	case $1 in
		packaging/* | snap/* | tools/package*.sh | tools/build-*.sh | \
			tools/check-appimage.sh | tools/check-snap.sh | \
			tools/source-archive.sh | tools/check-ghcr-auth.sh | \
			tests/test-package-*.sh | tests/test-source-archive.sh | \
			tests/test-release-tools.sh | tests/test-build-parity.sh | \
			tests/test-intl-generated-sources.sh)
			return 0
			;;
	esac
	return 1
}

is_ci_path()
{
	case $1 in
		.github/* | ci/* | tools/ci-*.sh | tools/classify-changes.sh | \
			tools/check-scope.sh | tools/find-test-targets.py | \
			tools/meson-test-selection.sh | tools/preflight*.sh | \
			tools/test-report.py | tools/run-quality.py | \
			tools/prune-actions-caches.py | \
			tools/check-*.py | tools/check-*.sh | tools/verify-*.sh | \
			tests/test-dual-ci.sh | tests/test-verification-gates.sh | \
			tests/test-ci-wait.sh | tests/test-result-report.sh | \
			tests/test-preflight*.sh | tests/expected-inventory.json)
			return 0
			;;
	esac
	return 1
}

is_build_path()
{
	case $1 in
		meson.build | */meson.build | meson_options.txt | meson/* | \
			meson.format | tools/meson.build | tests/expected-inventory.json | \
			po/*)
			return 0
			;;
	esac
	return 1
}

add_reason()
{
	reasons="${reasons}${reasons:+
}reason: $1"
}

add_fallback()
{
	fallbacks="${fallbacks}${fallbacks:+
}fallback: $1"
	fallback=true
}

classify_player_path()
{
	_path=$1
	_matched=false
	if is_window_path "$_path"; then
		_matched=true
		saw_window=true
		add_reason "window: $_path"
	fi
	if is_audio_path "$_path"; then
		_matched=true
		saw_audio=true
		add_reason "audio: $_path"
	fi
	if is_plugins_path "$_path"; then
		_matched=true
		saw_plugins=true
		add_reason "plugins: $_path"
	fi
	if is_packaging_path "$_path"; then
		_matched=true
		saw_packaging=true
		add_reason "packaging: $_path"
	fi
	if is_ci_path "$_path"; then
		_matched=true
		saw_ci=true
		add_reason "ci: $_path"
	fi
	if is_build_path "$_path"; then
		_matched=true
		saw_build=true
		add_reason "build: $_path"
	fi
	if [ "$_matched" = false ]; then
		add_fallback "$_path"
	fi
}

classify_path()
{
	if [ "$saw_path" = false ]; then
		scope=docs
		saw_path=true
	fi
	if is_packaging "$1"; then
		packaging=true
	fi
	case $1 in
		docs/* | site/* | *.md | .agents/*)
			add_reason "docs: $1"
			;;
		*)
			if is_agent_tooling "$1"; then
				case $scope in
					player) ;;
					*) scope=agent-tooling ;;
				esac
				add_reason "agent-tooling: $1"
			else
				scope=player
				classify_player_path "$1"
			fi
			;;
	esac
}

if [ "$#" -gt 0 ]; then
	for path do
		classify_path "$path"
	done
else
	while IFS= read -r path; do
		classify_path "$path"
	done
fi

if [ "$saw_path" = false ]; then
	scope=player
	add_fallback "no changed paths"
fi

selected=
if [ "$scope" = player ]; then
	if [ "$fallback" = true ]; then
		selected=$all_areas
	else
		if [ "$saw_window" = true ]; then
			selected="${selected}${selected:+ }window"
		fi
		if [ "$saw_audio" = true ]; then
			selected="${selected}${selected:+ }audio"
		fi
		if [ "$saw_plugins" = true ]; then
			selected="${selected}${selected:+ }plugins"
		fi
		if [ "$saw_packaging" = true ]; then
			selected="${selected}${selected:+ }packaging"
		fi
		if [ "$saw_ci" = true ]; then
			selected="${selected}${selected:+ }ci"
		fi
		if [ "$saw_build" = true ]; then
			selected="${selected}${selected:+ }build"
		fi
		if [ -z "$selected" ]; then
			add_fallback "unclassified player paths"
			selected=$all_areas
		fi
	fi
fi

deferred=
for area in $all_areas; do
	case " $selected " in
		*" $area "*) ;;
		*) deferred="${deferred}${deferred:+ }$area" ;;
	esac
done

if [ "$mode" = explain ]; then
	printf 'scope: %s\n' "$scope"
	printf 'packages: %s\n' "$packaging"
	printf 'areas: %s\n' "$selected"
	if [ -n "$reasons" ]; then
		printf '%s\n' "$reasons"
	fi
	if [ -n "$fallbacks" ]; then
		printf '%s\n' "$fallbacks"
	fi
	printf 'deferred-areas: %s\n' "$deferred"
elif [ "$mode" = areas ]; then
	if [ -n "$selected" ]; then
		printf '%s\n' "$selected"
	fi
elif [ "$mode" = scope ]; then
	if [ "$saw_path" = false ]; then
		echo player
	else
		printf '%s\n' "$scope"
	fi
elif [ "$mode" = packages ]; then
	printf '%s\n' "$packaging"
elif [ "$saw_path" = true ] && [ "$scope" != player ]; then
	echo false
else
	echo true
fi
