#!/usr/bin/env bash
#
# Build the emulator's SD card image from the files listed in
# sdcard/card_files.txt. They are first put together in build/sdcard/sd0
# and build/sdcard/sd1, so you can see what is on the card, then copied
# onto partitions 1 and 2 (SD0: and SD1:). Run from the repository root:
#
#   tools/make_sdcard.sh [image]          (default build/sdcard.img)
#
# The image is 64 MB, the emulator's card size, with two FAT16
# partitions of type 0x0E, as on the real card. Needs sfdisk,
# mkfs.fat (dosfstools), mcopy (mtools) and python3.

set -euo pipefail

image="${1:-build/sdcard.img}"
manifest=sdcard/card_files.txt
staging=build/sdcard
tests=build/sdcard_tests

image_megabytes=64
sector_size=512
# Partition start and size in sectors: 40 MB and 20 MB
partition_starts=(2048 83968)
partition_sizes=(81920 40960)
volume_labels=(SD0 SD1)

export MTOOLS_SKIP_CHECK=1      # mtools: do not complain about the made-up disk geometry

# The generated test cases
rm -rf "$tests"
python3 -I tools/make_sdcard_tests.py "$tests"

# Put the card's files together, in the order of the manifest: later
# lines can replace files of earlier ones
rm -rf "$staging"
mkdir -p "$staging/sd0" "$staging/sd1"
while read -r source target comment; do    # comment: anything after the target, such as "# how to build it"
    if [ -z "$source" ] || [ "${source:0:1}" = "#" ]; then
        continue
    fi
    volume="${target%%:*}"
    path="${target#*:}"
    path="${path#/}"
    case "${volume^^}" in
        SD0) folder="$staging/sd0" ;;
        SD1) folder="$staging/sd1" ;;
        *) echo "$manifest: unknown volume in $target" >&2; exit 1 ;;
    esac
    if [ -d "$source" ]; then
        mkdir -p "$folder/$path"
        cp -a "$source/." "$folder/$path/"     # -a: keep the dates, mcopy -m puts them on the card
    elif [ -f "$source" ]; then
        mkdir -p "$(dirname "$folder/$path")"
        cp -a "$source" "$folder/$path"
    else
        echo "Skipped $source: not there"
    fi
done < "$manifest"

# The image: partition table, then each partition formatted and filled
mkdir -p "$(dirname "$image")"
rm -f "$image"
truncate -s "${image_megabytes}M" "$image"

sfdisk --quiet "$image" <<END
label: dos
start=${partition_starts[0]}, size=${partition_sizes[0]}, type=e
start=${partition_starts[1]}, size=${partition_sizes[1]}, type=e
END

for index in 0 1; do
    # mkfs.fat wants the size in 1 KB blocks. -h: the sectors before the partition
    mkfs.fat -F 16 -n "${volume_labels[$index]}" -h "${partition_starts[$index]}" \
        --offset "${partition_starts[$index]}" "$image" $(( ${partition_sizes[$index]} / 2 )) \
        > /dev/null 2> >(grep -v "block count mismatch" >&2)    # It sees the whole image after the offset
    folder="$staging/sd${index}"
    if [ -n "$(ls -A "$folder")" ]; then
        mcopy -i "${image}@@$(( ${partition_starts[$index]} * sector_size ))" -s -m "$folder"/* ::/
    fi
done

# Attributes a host folder can not hold
if [ -f "$staging/sd0/test/hidden.txt" ]; then
    mattrib -i "${image}@@$(( ${partition_starts[0]} * sector_size ))" +h ::/test/hidden.txt
fi

echo "Made $image from $staging"
