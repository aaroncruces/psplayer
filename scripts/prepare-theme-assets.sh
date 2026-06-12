#!/usr/bin/env bash
# Purpose:
#   Prepare generated PSP texture files for every source image in src/themes/.
#
# Usage:
#   ./scripts/prepare-theme-assets.sh
#   PSPLAYER_THEME_RAW_FORMATS="rgba8888 rgb565" ./scripts/prepare-theme-assets.sh
#
# Used by:
#   PPSSPP and PSPLink run/debug scripts before building the app.
#
# Environment:
#   PSPLAYER_THEME_RAW_FORMATS   Space-separated raw formats to generate.
#                                Defaults to rgba8888 rgb565 rgba4444.
#
# State:
#   Scans src/themes/ for source images. PNG files named *_<width>x<height>.png
#   are treated as generated files and skipped. Missing generated PNG/raw files
#   are created next to their source images. Source checksums are stored in
#   .cache/theme-assets.tsv so generated files are refreshed when sources change.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
THEMES_DIR="$ROOT_DIR/src/themes"
CACHE_DIR="$ROOT_DIR/.cache"
CACHE_FILE="$CACHE_DIR/theme-assets.tsv"
NEW_CACHE_FILE="$CACHE_DIR/theme-assets.tsv.tmp"
MAX_TEXTURE_SIZE=512
RAW_FORMATS="${PSPLAYER_THEME_RAW_FORMATS:-rgba8888 rgb565 rgba4444}"

command -v magick >/dev/null
command -v cksum >/dev/null

is_source_image() {
	local path="$1"
	local name

	name="$(basename "$path")"
	case "$name" in
		*_[0-9]*x[0-9]*.png|*_[0-9]*x[0-9]*.PNG)
			return 1
			;;
	esac

	case "$path" in
		*.[pP][nN][gG]|*.[jJ][pP][gG]|*.[jJ][pP][eE][gG]|*.[wW][eE][bB][pP]|*.[bB][mM][pP])
			return 0
			;;
	esac

	return 1
}

nearest_power_of_two() {
	local value="$1"
	local power=1

	while [ "$power" -lt "$value" ]; do
		power=$((power * 2))
	done

	if [ "$power" -gt "$MAX_TEXTURE_SIZE" ]; then
		power="$MAX_TEXTURE_SIZE"
	fi

	printf '%s\n' "$power"
}

image_dimensions() {
	magick identify -format '%w %h' "$1"
}

checksum_file() {
	cksum "$1" | awk '{print $1 ":" $2}'
}

relative_path() {
	printf '%s\n' "${1#$ROOT_DIR/}"
}

cached_checksum() {
	local relative_source="$1"

	if [ ! -f "$CACHE_FILE" ]; then
		return 1
	fi

	awk -F '\t' -v path="$relative_source" '$1 == path { print $2; found = 1; exit } END { exit found ? 0 : 1 }' "$CACHE_FILE"
}

write_cache_entry() {
	local relative_source="$1"
	local checksum="$2"

	printf '%s\t%s\n' "$relative_source" "$checksum" >>"$NEW_CACHE_FILE"
}

raw_output_path() {
	local png_file="$1"
	local format="$2"
	local dir
	local name
	local base

	dir="$(dirname "$png_file")"
	name="$(basename "$png_file")"
	base="${name%.*}"
	printf '%s/%s.%s\n' "$dir" "$base" "$format"
}

generate_raw_files() {
	local png_file="$1"
	local force="$2"
	local format
	local output_file

	for format in $RAW_FORMATS; do
		output_file="$(raw_output_path "$png_file" "$format")"
		if [ "$force" != "1" ] && [ -f "$output_file" ]; then
			printf 'theme raw exists: %s\n' "${output_file#$ROOT_DIR/}"
			continue
		fi

		"$ROOT_DIR/scripts/transform-png-raw.sh" --format "$format" "$png_file"
	done
}

prepare_background_image() {
	local source_file="$1"
	local dir="$2"
	local safe_name="$3"
	local force="$4"
	local screen_png="$dir/${safe_name}_480x272.png"
	local texture_png="$dir/${safe_name}_512x512.png"
	local tmp_screen

	if [ "$force" != "1" ] && [ -f "$screen_png" ]; then
		printf 'theme png exists: %s\n' "${screen_png#$ROOT_DIR/}"
	else
		tmp_screen="$(mktemp "${TMPDIR:-/tmp}/psplayer-bg-screen.XXXXXX.png")"
		magick "$source_file" -auto-orient -resize '480x272^' -gravity center -extent 480x272 "$tmp_screen"
		cp "$tmp_screen" "$screen_png"
		rm -f "$tmp_screen"
		printf 'theme png %s: %s\n' "$([ "$force" = "1" ] && printf 'updated' || printf 'created')" "${screen_png#$ROOT_DIR/}"
	fi

	if [ "$force" != "1" ] && [ -f "$texture_png" ]; then
		printf 'theme png exists: %s\n' "${texture_png#$ROOT_DIR/}"
	else
		magick "$screen_png" -background none -gravity northwest -extent 512x512 "$texture_png"
		printf 'theme png %s: %s\n' "$([ "$force" = "1" ] && printf 'updated' || printf 'created')" "${texture_png#$ROOT_DIR/}"
	fi

	generate_raw_files "$texture_png" "$force"
}

prepare_home_menu_background_image() {
	local source_file="$1"
	local dir="$2"
	local safe_name="$3"
	local force="$4"
	local dimensions
	local visible_width
	local visible_height
	local texture_width
	local texture_height
	local screen_png
	local texture_png

	dimensions="$(image_dimensions "$source_file")"
	visible_width="${dimensions%% *}"
	visible_height="${dimensions##* }"
	texture_width="$(nearest_power_of_two "$visible_width")"
	texture_height="$(nearest_power_of_two "$visible_height")"
	screen_png="$dir/${safe_name}_${visible_width}x${visible_height}.png"
	texture_png="$dir/${safe_name}_${texture_width}x${texture_height}.png"

	if [ "$force" != "1" ] && [ -f "$screen_png" ]; then
		printf 'theme png exists: %s\n' "${screen_png#$ROOT_DIR/}"
	else
		magick "$source_file" -auto-orient "$screen_png"
		printf 'theme png %s: %s\n' "$([ "$force" = "1" ] && printf 'updated' || printf 'created')" "${screen_png#$ROOT_DIR/}"
	fi

	if [ "$force" != "1" ] && [ -f "$texture_png" ]; then
		printf 'theme png exists: %s\n' "${texture_png#$ROOT_DIR/}"
	else
		magick "$screen_png" -background none -gravity northwest -extent "${texture_width}x${texture_height}" "$texture_png"
		printf 'theme png %s: %s\n' "$([ "$force" = "1" ] && printf 'updated' || printf 'created')" "${texture_png#$ROOT_DIR/}"
	fi

	generate_raw_files "$texture_png" "$force"
}

prepare_texture_image() {
	local source_file="$1"
	local dir="$2"
	local safe_name="$3"
	local force="$4"
	local tmp_png
	local dimensions
	local width
	local height
	local texture_width
	local texture_height
	local texture_png

	tmp_png="$(mktemp "${TMPDIR:-/tmp}/psplayer-theme-source.XXXXXX.png")"
	magick "$source_file" -auto-orient -resize "${MAX_TEXTURE_SIZE}x${MAX_TEXTURE_SIZE}>" "$tmp_png"

	dimensions="$(image_dimensions "$tmp_png")"
	width="${dimensions%% *}"
	height="${dimensions##* }"
	texture_width="$(nearest_power_of_two "$width")"
	texture_height="$(nearest_power_of_two "$height")"
	texture_png="$dir/${safe_name}_${texture_width}x${texture_height}.png"

	if [ "$force" != "1" ] && [ -f "$texture_png" ]; then
		printf 'theme png exists: %s\n' "${texture_png#$ROOT_DIR/}"
	else
		magick "$tmp_png" -background none -gravity northwest -extent "${texture_width}x${texture_height}" "$texture_png"
		printf 'theme png %s: %s\n' "$([ "$force" = "1" ] && printf 'updated' || printf 'created')" "${texture_png#$ROOT_DIR/}"
	fi

	rm -f "$tmp_png"
	generate_raw_files "$texture_png" "$force"
}

prepare_source_image() {
	local source_file="$1"
	local dir
	local name
	local base
	local safe_name
	local source_checksum
	local old_checksum
	local force=0
	local relative_source

	dir="$(dirname "$source_file")"
	name="$(basename "$source_file")"
	base="${name%.*}"
	safe_name="${base// /_}"
	relative_source="$(relative_path "$source_file")"
	source_checksum="$(checksum_file "$source_file")"

	if old_checksum="$(cached_checksum "$relative_source")"; then
		if [ "$old_checksum" != "$source_checksum" ]; then
			force=1
			printf 'theme source changed: %s\n' "$relative_source"
		fi
	else
		force=1
		printf 'theme source new: %s\n' "$relative_source"
	fi

	case "$dir/" in
		*/images/backgrounds/)
			if [ "$safe_name" = "home_menu_background" ]; then
				prepare_home_menu_background_image "$source_file" "$dir" "$safe_name" "$force"
			else
				prepare_background_image "$source_file" "$dir" "$safe_name" "$force"
			fi
			;;
		*)
			prepare_texture_image "$source_file" "$dir" "$safe_name" "$force"
			;;
	esac

	write_cache_entry "$relative_source" "$source_checksum"
}

if [ ! -d "$THEMES_DIR" ]; then
	printf 'Theme directory does not exist: %s\n' "$THEMES_DIR" >&2
	exit 0
fi

printf 'Preparing theme assets under %s\n' "${THEMES_DIR#$ROOT_DIR/}"
mkdir -p "$CACHE_DIR"
: >"$NEW_CACHE_FILE"
trap 'rm -f "$NEW_CACHE_FILE"' EXIT

while IFS= read -r -d '' source_file; do
	if is_source_image "$source_file"; then
		prepare_source_image "$source_file"
	fi
done < <(find "$THEMES_DIR" -type f -print0 | sort -z)

mv "$NEW_CACHE_FILE" "$CACHE_FILE"
trap - EXIT
printf 'Theme assets ready.\n'
