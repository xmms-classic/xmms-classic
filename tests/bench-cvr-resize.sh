#!/bin/sh
# Manual CoverViewerXP resize benchmark helper, not a registered test.
# Run from any directory: sh /path/to/checkout/tests/bench-cvr-resize.sh
# Only needs a C compiler and pkg-config gtk4/gdk-pixbuf-2.0/cairo/gmodule-2.0.
# To compare a baseline checkout, copy tests/cvr_resize_bench.c,
# tests/cvr_resize_bench.h and this script into its tests/ directory first.
set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd)
cd "$root"

tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/cvr-bench-bin.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

cat > "$tmpdir/i18n.h" <<'EOF'
#define _(String) (String)
#define N_(String) (String)
EOF

cat > "$tmpdir/stubs.c" <<'EOF'
#include <gtk/gtk.h>
#include "libxmms/xmmsctrl.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/main.h"
Config cfg;
gint util_to_logical(gint device_px) { return device_px; }
gdouble util_to_logical_scale(gdouble skin_scale) { return skin_scale; }
void util_set_default_window_size(GtkWindow *w, gint dw, gint dh) { (void) w; (void) dw; (void) dh; }
void widget_surface_root_origin(GtkWidget *w, gint *x, gint *y) { (void) w; if (x) *x = 0; if (y) *y = 0; }
void xmms_remote_play(gint s) { (void) s; }
void xmms_remote_pause(gint s) { (void) s; }
void xmms_remote_stop(gint s) { (void) s; }
void xmms_remote_main_win_toggle(gint s, gboolean show) { (void) s; (void) show; }
void xmms_remote_eject(gint s) { (void) s; }
void xmms_remote_playlist_prev(gint s) { (void) s; }
void xmms_remote_playlist_next(gint s) { (void) s; }
void xmms_remote_toggle_repeat(gint s) { (void) s; }
void xmms_remote_toggle_shuffle(gint s) { (void) s; }
Skin *skin = NULL;
GdkRGBA *get_skin_color(SkinColorIndex si) { static GdkRGBA c = {0,0,0,1}; (void) si; return &c; }
int skin_get_id(void) { return 1; }
void skin_draw_pixmap(cairo_t *cr, SkinIndex si, gint xs, gint ys, gint xd, gint yd, gint w, gint h)
{ (void) cr; (void) si; (void) xs; (void) ys; (void) xd; (void) yd; (void) w; (void) h; }
EOF

srcs="cvr_lrc.c cvr_paths.c cvr_config.c cvr_metadata.c cvr_id3.c cvr_ogg.c cvr_covers.c cvr_cover_ops.c cvr_draw.c cvr_scale.c cvr_frame.c cvr_controls.c cvr_title.c cvr_thumb.c cvr_state.c"

if [ -f General/coverviewerxp/cvr_cache.c ]; then
	srcs="$srcs cvr_cache.c"
fi
if [ -f General/coverviewerxp/cvr_resize.c ]; then
	srcs="$srcs cvr_resize.c"
fi

set -- -std=gnu17 -O2 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 \
	-DDATA_DIR='"/fallback/data"' -DXMMS_SOURCE_DIR='"/fallback/source"' \
	-DBUILD_PLUGIN_DIR='"/tmp"' -Wno-deprecated-declarations \
	-I"$tmpdir" -I. -IGeneral/coverviewerxp -Ilibxmms -Ixmms
for s in $srcs; do
	set -- "$@" "General/coverviewerxp/$s"
done

cc -DCVR_BENCH_STANDALONE $(pkg-config --cflags gtk4 gdk-pixbuf-2.0 cairo gmodule-2.0) \
	"$@" Input/audio-tags.c libxmms/configfile.c "$tmpdir/stubs.c" \
	tests/cvr_resize_bench.c -o "$tmpdir/cvr-resize-bench" \
	$(pkg-config --libs gtk4 gdk-pixbuf-2.0 cairo gmodule-2.0) -lm -ldl -pthread

"$tmpdir/cvr-resize-bench"
