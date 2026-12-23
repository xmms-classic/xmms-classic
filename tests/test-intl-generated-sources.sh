#!/bin/sh
# Contract test for the Meson gettext configuration after the retirement of
# the vendored intl/ tree and Automake gettext scaffolding (xmms-classic-9bj.11.1).
set -eu

root=${1:-$(CDPATH='' cd -- "$(dirname "$0")/.." && pwd -P)}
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

require_text()
{
	file=$1
	text=$2
	description=$3
	if test -f "$root/$file" && grep -F -- "$text" "$root/$file" >/dev/null; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_absent()
{
	if test -e "$root/$1"; then
		not_ok "retires $1"
	else
		ok "retires $1"
	fi
}

require_nonempty()
{
	file=$1
	description=$2
	if test -s "$root/$file"; then
		ok "$description"
	else
		not_ok "$description"
	fi
}

require_text meson.build 'gettext' \
	'probes libc gettext without compiling vendored sources'
require_text po/meson.build 'i18n.gettext(' \
	'builds translation catalogs with the Meson i18n module'
require_text po/meson.build '--from-code=UTF-8' \
	'passes the gettext source encoding explicitly'
require_text po/Makevars 'XGETTEXT_OPTIONS' \
	'keeps the xgettext keyword options for extraction checks'
require_nonempty po/POTFILES.in 'lists translatable source files'
require_nonempty po/LINGUAS 'lists the translated languages'
require_absent intl
require_absent intl/Makefile.in
require_absent po/Makefile.in.in
require_absent po/stamp-po
require_absent po/remove-potcdate.sin

if test "$failures" -ne 0; then
	echo "$failures gettext configuration checks failed" >&2
	exit 1
fi
