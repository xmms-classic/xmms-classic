# Translations: compile po/*.po from LINGUAS with msgfmt and install
# share/locale/<lang>/LC_MESSAGES/xmms.mo. The vendored intl/ is not built;
# glibc supplies gettext (root meson.build probes the libc functions).
if enable_nls
  i18n = import('i18n')
  i18n.gettext(
    'xmms',
    args: ['--keyword=N_', '--from-code=UTF-8', '--add-comments=TRANSLATORS:'],
  )
endif
