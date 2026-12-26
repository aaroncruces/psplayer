#!/usr/bin/env bash
# Purpose:
#   Convert one PNG into the padded or unpadded pixel layout supplied by the caller.
#
# Usage:
#   ./scripts/transform-png-raw.sh --format rgba8888 src/themes/default/images/backgrounds/home.png
#   ./scripts/transform-png-raw.sh -f 565 src/themes/default/images/backgrounds/home.png
#
# Use manually for individual legacy images.
#   The Classic build packs icon sheets directly in scripts/runtime_assets.py.
#
# Environment:
#   Requires ImageMagick's `magick` command and python3.
#
# State:
#   Writes <original_name>_<width>x<height>.<format> next to the input image.
set -euo pipefail

MAX_TEXTURE_SIZE=512
format="rgba8888"

# Print the accepted pixel formats to standard error. The caller chooses the exit status
# so requesting help succeeds while a missing argument fails.
usage() {
	printf 'Usage: %s [-f rgba8888|8888|rgb565|565|rgba4444|4444] image.png\n' "$0" >&2
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		-f|--format)
			if [ "$#" -lt 2 ]; then
				printf 'Missing value for %s\n' "$1" >&2
				usage
				exit 2
			fi
			format="$2"
			shift 2
			;;
		-h|--help)
			usage
			exit 0
			;;
		--)
			shift
			break
			;;
		-*)
			printf 'Unknown option: %s\n' "$1" >&2
			usage
			exit 2
			;;
		*)
			break
			;;
	esac
done

if [ "$#" -ne 1 ]; then
	usage
	exit 2
fi

input_file="$1"

case "$format" in
	rgba8888|8888)
		format="rgba8888"
		;;
	rgb565|565)
		format="rgb565"
		;;
	rgba4444|4444)
		format="rgba4444"
		;;
	*)
		printf 'Unsupported format: %s\n' "$format" >&2
		usage
		exit 2
		;;
esac

if [ ! -f "$input_file" ]; then
	printf 'PNG file does not exist: %s\n' "$input_file" >&2
	exit 1
fi

case "$input_file" in
	*.[pP][nN][gG])
		;;
	*)
		printf 'Input must be a PNG file: %s\n' "$input_file" >&2
		exit 2
		;;
esac

command -v magick >/dev/null
command -v python3 >/dev/null

dimensions="$(magick identify -format '%w %h' "$input_file")"
width="${dimensions%% *}"
height="${dimensions##* }"

if [ "$width" -gt "$MAX_TEXTURE_SIZE" ] || [ "$height" -gt "$MAX_TEXTURE_SIZE" ]; then
	printf 'PNG exceeds max PSP texture size %sx%s: %sx%s %s\n' \
		"$MAX_TEXTURE_SIZE" "$MAX_TEXTURE_SIZE" "$width" "$height" "$input_file" >&2
	exit 1
fi

input_dir="$(dirname "$input_file")"
input_name="$(basename "$input_file")"
base_name="${input_name%.*}"
safe_name="${base_name// /_}"
dimension_suffix="_${width}x${height}"
case "$safe_name" in
	*"$dimension_suffix")
		output_base="$safe_name"
		;;
	*)
		output_base="${safe_name}${dimension_suffix}"
		;;
esac
output_file="$input_dir/${output_base}.${format}"

printf 'Transforming PNG to raw texture:\n'
printf '  input:  %s\n' "$input_file"
printf '  size:   %sx%s\n' "$width" "$height"
printf '  format: %s\n' "$format"
printf '  output: %s\n' "$output_file"

rgba_tmp="$(mktemp "${TMPDIR:-/tmp}/psp-texture.XXXXXX.rgba")"
trap 'rm -f "$rgba_tmp"' EXIT
magick "$input_file" -depth 8 rgba:"$rgba_tmp"

case "$format" in
	rgba8888)
		# Raw 8-bit red, green, blue, alpha bytes for each pixel.
		cp "$rgba_tmp" "$output_file"
		;;
	rgb565)
		# Raw little-endian 16-bit RGB 5:6:5 pixels.
		python3 - "$rgba_tmp" "$output_file" <<'PY'
import sys

input_path, output_path = sys.argv[1], sys.argv[2]
data = open(input_path, "rb").read()
with open(output_path, "wb") as out:
    for index in range(0, len(data), 4):
        red = data[index]
        green = data[index + 1]
        blue = data[index + 2]
        pixel = ((blue >> 3) << 11) | ((green >> 2) << 5) | (red >> 3)
        out.write(pixel.to_bytes(2, "little"))
PY
		;;
	rgba4444)
		# Raw little-endian 16-bit RGBA 4:4:4:4 pixels.
		python3 - "$rgba_tmp" "$output_file" <<'PY'
import sys

input_path, output_path = sys.argv[1], sys.argv[2]
data = open(input_path, "rb").read()
with open(output_path, "wb") as out:
    for index in range(0, len(data), 4):
        red = data[index]
        green = data[index + 1]
        blue = data[index + 2]
        alpha = data[index + 3]
        pixel = ((alpha >> 4) << 12) | ((blue >> 4) << 8) | ((green >> 4) << 4) | (red >> 4)
        out.write(pixel.to_bytes(2, "little"))
PY
		;;
esac

printf 'Done.\n'
