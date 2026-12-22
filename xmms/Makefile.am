SUBDIRS = defskin

xmmsincludedir = $(includedir)/xmms

bin_PROGRAMS = xmms-classic

noinst_LIBRARIES = libbitmapfont.a libgtktheme.a
libbitmapfont_a_SOURCES = bitmapfont.c bitmapfont.h
libgtktheme_a_SOURCES = gtktheme.c gtktheme.h

xmms_classic_LDFLAGS = -export-dynamic @XMMS_PORTABLE_RPATH@
xmms_classic_LDADD = @GTK_LIBS@ @PTHREAD_LIBS@ @SM_LIBS@ @VM_LIBS@ \
@POSIX_LIBS@ $(top_builddir)/libxmms/libxmms.la libbitmapfont.a libgtktheme.a \
@LTLIBINTL@ -lX11 -lXext -lm -lz -lgmodule-2.0 \
@GTK_MCP_LIBS@

XMMS_PREFS_BUILD_PATH = $(CURDIR)/../prefs/xmms-prefs
XMMS_VIS_BUILD_PATH = $(CURDIR)/../vis/xmms-vis

INCLUDES = @GTK_CFLAGS@ @XMMS_DEFINES@ @GTK_MCP_CFLAGS@ \
-I$(top_builddir)/intl -I$(top_srcdir) \
-DXMMS_PREFS_BUILD_PATH=\"$(XMMS_PREFS_BUILD_PATH)\" \
-DXMMS_VIS_BUILD_PATH=\"$(XMMS_VIS_BUILD_PATH)\"


xmms_classic_SOURCES =  bmp.c bmp.h \
skin.c skin.h \
util.h \
util_config.c util_config.h \
util_text.c util_text.h \
util_font.c util_font.h \
util_scale.c util_scale.h \
util_menu.c util_menu.h \
flyout_menu.c flyout_menu.h flyout_menu_nav.c \
util_dialog.c util_dialog.h \
util_addurl.c util_addurl.h \
util_filebrowser.c util_filebrowser.h \
output.c output.h \
fft.c fft.h \
input.c input.h \
effect.c effect.h \
general.c general.h \
visualization.c visualization.h \
vis_frame.c vis_frame.h \
fullscreen.c fullscreen.h \
pluginenum.c pluginenum.h \
outputplugin.c outputplugin.h \
playlist.c playlist.h \
playlist_internal.h \
playlist_notify.c playlist_notify.h \
playlist_playback.c \
playlist_load.c \
playlist_sort.c \
playlist_info.c \
playlist_api.c \
controlsocket.c controlsocket.h \
controlsocket_actions.c controlsocket_internal.h \
control_server.c control_server.h \
control_backend.c control_backend.h \
vis_host_plugins.c vis_host_plugins.h \
vis_host_lifecycle.c vis_host_lifecycle.h \
vis_host_control.c vis_host_control.h \
dock.c dock.h \
skinnedwin.c skinnedwin.h \
skinnedwin_chrome.c skinnedwin_chrome.h \
skinnedwin_layout.c skinnedwin_internal.h \
widget.c widget.h \
sbutton.c sbutton.h \
pbutton.c pbutton.h \
tbutton.c tbutton.h \
textbox.c textbox.h \
menurow.c menurow.h \
hslider.c hslider.h \
monostereo.c monostereo.h \
vis.c vis.h \
svis.c svis.h \
number.c number.h \
playstatus.c playstatus.h \
playlist_list.c playlist_list.h \
playlist_slider.c playlist_slider.h \
playlist_popup.c playlist_popup.h \
eq_graph.c eq_graph.h \
eq_slider.c eq_slider.h \
eq_state.c eq_state.h \
main.c main.h \
main_internal.h \
mainwin_menu.c mainwin_menu.h \
mainwin_menu_build.c mainwin_menu_build.h \
mainwin_menu_table.c mainwin_menu_table.h \
mainwin_config.c mainwin_config.h \
mainwin_window.c mainwin_window.h \
mainwin_events.c mainwin_events.h \
mainwin_dialogs.c mainwin_dialogs.h \
mainwin_list.c mainwin_list.h \
mainwin_playlist_dialog.c mainwin_playlist_dialog.h \
mainwin_jtf.c mainwin_jtf.h \
mainwin_queue.c mainwin_queue.h \
jtf_search.c jtf_search.h \
mainwin_controls.c mainwin_controls.h \
mainwin_menu_cb.c mainwin_menu_cb.h \
mainwin_icons.c mainwin_icons.h \
mainwin_create.c mainwin_create.h \
mainwin_view.c mainwin_view.h \
mainwin_volume.c mainwin_volume.h \
mainwin_idle.c mainwin_idle.h \
cmdline.c cmdline.h \
gtk_mcp.c \
skinwin.c skinwin.h \
prefs_config.c prefs_config.h \
prefs_launch.c prefs_launch.h \
playlistwin.c playlistwin.h \
playlistwin_internal.h \
playlistwin_content.c \
playlistwin_input.c \
playlistwin_dialogs.c \
playlistwin_menu.c \
playlistwin_delete.c \
eq_presets.c eq_presets.h \
eq_presets_winamp.c \
eq_presets_group.c \
eq_presets_ui.c eq_presets_ui.h \
eq_presets_dialog.c eq_presets_dialog.h \
eq_presets_manage.c \
eq_presets_files.c \
eq_presets_group_list.c \
eq_presets_dialog_internal.h \
equalizer.c equalizer.h \
equalizer_internal.h \
equalizer_window.c \
equalizer_keys.c \
hints.c hints.h \
sm.c sm.h \
plugin.h \
xmms.h \
getopt.c getopt1.c getopt.h \
urldecode.c urldecode.h \
dnd.c dnd.h \
mkdtemp.c

EXTRA_DIST= app-icon.png xmms_logo.xpm xmms_icon_32.xpm \
	xmms_icon_48.xpm xmms_icon_64.xpm xmms_icon_128.xpm xmms_mini.xpm

xmmsinclude_HEADERS = plugin.h fullscreen.h
