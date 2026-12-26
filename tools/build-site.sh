#!/bin/sh
# Assemble the website into OUTPUT_DIRECTORY: site/ plus the images it uses,
# copied from the files that already hold them. The result is what
# .github/workflows/pages.yml publishes to xmms-classic.github.io.
#
# Preview it locally with:
#   tools/build-site.sh /tmp/xmms-site && python3 -m http.server -d /tmp/xmms-site
set -eu

if test "$#" -ne 1; then
	echo "usage: $0 OUTPUT_DIRECTORY" >&2
	exit 2
fi

root=$(cd "$(dirname "$0")/.." && pwd)
output_dir=$1

if test -d "$output_dir" && test -n "$(ls -A "$output_dir")"; then
	echo "error: output directory is not empty: $output_dir" >&2
	exit 1
fi

mkdir -p "$output_dir/assets/images"
cp -R "$root/site/." "$output_dir/"

# name in the site:file in the repository
while IFS=: read -r name source; do
	cp "$root/$source" "$output_dir/assets/images/$name"
done <<'EOF'
icon-16.png:packaging/icons/hicolor/16x16/apps/xmms.png
icon-32.png:packaging/icons/hicolor/32x32/apps/xmms.png
icon-256.png:packaging/icons/hicolor/256x256/apps/xmms.png
screencast.gif:docs/images/screencast.gif
classic.png:docs/images/xmms.png
EOF

# Serve the files as they are, without a Jekyll build.
touch "$output_dir/.nojekyll"

# Check local links and assets on every top-level page.
missing=0
for page in "$output_dir"/*.html; do
	for url in $(grep -oE '(href|src)="[^"#:]+"' "$page" |
		sed -E 's/^[a-z]+="//; s/"$//' | sort -u); do
		if test ! -e "$output_dir/$url"; then
			echo "error: ${page##*/} references a missing file: $url" >&2
			missing=1
		fi
	done
done
test "$missing" -eq 0

find "$output_dir" -type f | sort
