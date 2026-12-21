# Generated localization header in the <xmms/i18n.h> build-tree layout used by
# the Autotools build and by libxmms's "../xmms/i18n.h" includes.
conf_nls = configuration_data()
if enable_nls
  conf_nls.set('ENABLE_NLS', 1)
endif
i18n_h = configure_file(
  input: '../meson/i18n.h.meson',
  output: 'i18n.h',
  configuration: conf_nls,
)
