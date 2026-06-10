#!/usr/bin/env bash
# Purpose:
#   Convert one source image into PSP background PNG assets.
#
# Usage:
#   ./scripts/resize-psp-background.sh "src/themes/default/images/backgrounds/My Image.jpg"
#
# Used by:
#   Manual theme preparation for source images under src/themes/default/images/backgrounds/.
#
# Environment:
#   Requires ImageMagick's `magick` command.
#
# State:
#   Writes <original_name>_480x272.png and <original_name>_512x512.png next to
#   the input image. Spaces in output filenames are replaced with underscores.
set -euo pipefail

if [ "$#" -ne 1 ]; then
	printf 'Usage: %s image-file\n' "$0" >&2
	exit 2
fi

input_file="$1"

if [ ! -f "$input_file" ]; then
	printf 'Image file does not exist: %s\n' "$input_file" >&2
	exit 1
fi

command -v magick >/dev/null

input_dir="$(dirname "$input_file")"
input_name="$(basename "$input_file")"
base_name="${input_name%.*}"
extension="${input_name##*.}"
safe_name="${base_name// /_}"
screen_output_file="$input_dir/${safe_name}_480x272.png"
texture_output_file="$input_dir/${safe_name}_512x512.png"
png_input="$input_file"
tmp_png=""

case "$extension" in
	[pP][nN][gG])
		;;
	*)
		tmp_png="$(mktemp "${TMPDIR:-/tmp}/psp-bg-source.XXXXXX.png")"
		png_input="$tmp_png"
		;;
esac

printf 'Preparing PSP background:\n'
printf '  input:          %s\n' "$input_file"
printf '  screen output:  %s\n' "$screen_output_file"
printf '  texture output: %s\n' "$texture_output_file"

if [ -n "$tmp_png" ]; then
	printf '  intermediate png: %s\n' "$tmp_png"
	magick "$input_file" -auto-orient "$tmp_png"
fi

tmp_screen_file="$(mktemp "${TMPDIR:-/tmp}/psp-bg-screen.XXXXXX.png")"
trap 'rm -f "$tmp_png" "$tmp_screen_file"' EXIT

# Resize to cover 480x272, crop the overflow from the center, and normalize to
# PNG. This preserves the PSP screen aspect ratio without letterboxing.
magick "$png_input" -resize '480x272^' -gravity center -extent 480x272 "$tmp_screen_file"
cp "$tmp_screen_file" "$screen_output_file"

# GU textures need power-of-two dimensions. Keep the visible PSP background in
# the top-left 480x272 area and pad the rest of the 512x512 texture canvas.
magick "$tmp_screen_file" -background none -gravity northwest -extent 512x512 "$texture_output_file"

printf 'Done.\n'
