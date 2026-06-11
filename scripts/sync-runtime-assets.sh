#!/usr/bin/env bash
# Purpose:
#   Sync generated runtime asset folders without copying unchanged files.
#
# Usage:
#   ./scripts/sync-runtime-assets.sh src/themes release/themes
#
# Used by:
#   makefile -> runtime_theme_assets
#
# Environment:
#   None.
#
# State:
#   Copies files that are missing or different in the destination. Removes
#   destination files that no longer exist in the source tree.
set -euo pipefail

if [ "$#" -ne 2 ]; then
	printf 'Usage: %s source-dir destination-dir\n' "$0" >&2
	exit 2
fi

source_dir="$1"
destination_dir="$2"

if [ ! -d "$source_dir" ]; then
	printf 'Source directory does not exist: %s\n' "$source_dir" >&2
	exit 1
fi

mkdir -p "$destination_dir"

while IFS= read -r -d '' source_file; do
	relative_path="${source_file#$source_dir/}"
	destination_file="$destination_dir/$relative_path"

	if [ -f "$destination_file" ] && cmp -s "$source_file" "$destination_file"; then
		continue
	fi

	mkdir -p "$(dirname "$destination_file")"
	cp "$source_file" "$destination_file"
	printf 'asset copied: %s\n' "$destination_file"
done < <(find "$source_dir" -type f ! -name '.gitkeep' -print0 | sort -z)

while IFS= read -r -d '' destination_file; do
	relative_path="${destination_file#$destination_dir/}"
	source_file="$source_dir/$relative_path"

	if [ -f "$source_file" ]; then
		continue
	fi

	rm -f "$destination_file"
	printf 'asset removed: %s\n' "$destination_file"
done < <(find "$destination_dir" -type f -print0 | sort -z)
