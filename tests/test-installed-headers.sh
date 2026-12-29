#!/bin/sh
set -u

top_builddir=${1:-..}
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

stage=$(mktemp -d "${TMPDIR:-/tmp}/xmms installed headers üñïçødé.XXXXXX") || exit 1
trap 'rm -rf "$stage"' EXIT HUP INT TERM

if DESTDIR="$stage/root" meson install -C "$top_builddir" --no-rebuild \
	--tags devel >"$stage/install.log" 2>&1; then
	ok "staged install succeeds"
else
	not_ok "staged install succeeds"
	cat "$stage/install.log" >&2
	exit 1
fi

header=$(find "$stage/root" -type f -path '*/include/xmms/plugin.h' |
	head -n 1)
if [ -z "$header" ]; then
	not_ok "staged install includes xmms/plugin.h"
	exit 1
fi
ok "staged install includes xmms/plugin.h"
include_root=${header%/xmms/plugin.h}
for name in configfile.h xmmsctrl.h plugin.h; do
	if [ -f "$include_root/xmms/$name" ]; then
		ok "staged install includes xmms/$name"
	else
		not_ok "staged install includes xmms/$name"
	fi
done

glib_cflags=$(pkg-config --cflags glib-2.0 2>/dev/null || :)
cat > "$stage/extension.c" <<'EOF'
#include <xmms/plugin.h>

static InputPlugin plugin;

static gboolean set_db(int on, gfloat preamp, const gfloat *bands)
{
	(void) on;
	(void) preamp;
	(void) bands;
	return TRUE;
}

static gboolean band_hz(double *out)
{
	guint i;

	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		out[i] = 31.25 * (double) (1u << i);
	return TRUE;
}

static const XmmsInputEqDbV1 extension = {
	.magic = XMMS_INPUT_EQ_DB_V1_MAGIC,
	.version = XMMS_INPUT_EQ_DB_V1_VERSION,
	.struct_size = sizeof (XmmsInputEqDbV1),
	.plugin = &plugin,
	.set_eq_db = set_db,
	.get_band_hz = band_hz,
	.band_count = XMMS_INPUT_EQ_DB_BANDS,
};

const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *descriptor)
{
	return descriptor == &plugin ? &extension : NULL;
}

InputPlugin *get_iplugin_info(void)
{
	plugin.description = "installed header fixture";
	return &plugin;
}
EOF

# shellcheck disable=SC2086
if cc -shared -fPIC -Wall -Wextra -Werror -I"$include_root" \
	$glib_cflags "$stage/extension.c" -o "$stage/extension.so" \
	>"$stage/extension.log" 2>&1; then
	ok "sample module compiles against installed headers"
else
	not_ok "sample module compiles against installed headers"
	cat "$stage/extension.log" >&2
fi
if nm -D --defined-only "$stage/extension.so" 2>/dev/null |
	awk 'NF >= 3 { print $3 }' | grep -qx get_iplugin_eq_db_v1; then
	ok "sample module exports get_iplugin_eq_db_v1"
else
	not_ok "sample module exports get_iplugin_eq_db_v1"
fi

cat > "$stage/consumer.c" <<'EOF'
#include <stddef.h>
#include <xmms/plugin.h>

int main(void)
{
	if (sizeof (InputPlugin) != 24 * sizeof (void *))
		return 1;
	if (offsetof(InputPlugin, set_eq) != 12 * sizeof (void *))
		return 2;
	if (offsetof(InputPlugin, output) != 23 * sizeof (void *))
		return 3;
	if (XMMS_INPUT_EQ_DB_BANDS != 10)
		return 4;
	if (sizeof (XmmsInputEqDbV1) == 0)
		return 5;
	return 0;
}
EOF
# shellcheck disable=SC2086
if cc -Wall -Wextra -Werror -I"$include_root" $glib_cflags \
	"$stage/consumer.c" -o "$stage/consumer" >"$stage/consumer.log" 2>&1 &&
	"$stage/consumer"; then
	ok "sample consumer compiles runs against installed headers"
else
	not_ok "sample consumer compiles runs against installed headers"
	cat "$stage/consumer.log" >&2
fi

if [ "$failures" -ne 0 ]; then
	echo "$failures installed header checks failed" >&2
	exit 1
fi
