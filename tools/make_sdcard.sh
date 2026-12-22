#!/usr/bin/env bash
#
# Build the emulator's SD card image from the files listed in
# sdcard/card_files.txt. They are first put together in build/sdcard/sd0,
# sd1 and sd2, so you can see what is on the card, then copied onto
# partitions 1 to 3 (SD0:, SD1: and SD2:). Run from the repository root:
#
#   tools/make_sdcard.sh [image]          (default build/sdcard.img)
#
# The image is 64 MB, the emulator's card size, with FAT16 partitions of
# type 0x0E, as on the real card. SD2: is a small one for testing a full
# disk: one sector per cluster, and a filler file that leaves only
# sd2_free_clusters free. Needs mkfs.fat (dosfstools), mcopy and
# mdir (mtools) and python3.

set -euo pipefail

image="${1:-build/sdcard.img}"
manifest=sdcard/card_files.txt
staging=build/sdcard
tests=build/sdcard_tests

image_megabytes=64
sector_size=512
# Partition start and size in sectors: 40 MB, 20 MB, and the 3 MB left
partition_starts=(2048 83968 124928)
partition_sizes=(81920 40960 6144)
volume_labels=(SD0 SD1 SD2)
# Sectors per cluster, "" for what mkfs.fat picks. One for SD2: as small
# as FAT16 goes (it needs 4085 clusters at least), and many cluster ends
cluster_sizes=("" "" 1)
sd2_free_clusters=50

export MTOOLS_SKIP_CHECK=1      # mtools: do not complain about the made-up disk geometry

# The generated test cases
rm -rf "$tests"
python3 -I tools/make_sdcard_tests.py "$tests"

# Put the card's files together, in the order of the manifest: later
# lines can replace files of earlier ones
rm -rf "$staging"
mkdir -p "$staging/sd0" "$staging/sd1" "$staging/sd2"
while read -r source target comment; do    # comment: anything after the target, such as "# how to build it"
    if [ -z "$source" ] || [ "${source:0:1}" = "#" ]; then
        continue
    fi
    volume="${target%%:*}"
    path="${target#*:}"
    path="${path#/}"
    case "$(echo "$volume" | tr '[:lower:]' '[:upper:]')" in
        SD0) folder="$staging/sd0" ;;
        SD1) folder="$staging/sd1" ;;
        SD2) folder="$staging/sd2" ;;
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

python3 -I - "$image" "${partition_starts[@]}" "${partition_sizes[@]}" <<'END'
import struct, sys
numbers = [int(argument) for argument in sys.argv[2:]]
count = len(numbers) // 2
with open(sys.argv[1], "r+b") as image:
    for index in range(count):
        # Not bootable, type 0x0E (FAT16 LBA), CHS fields unused
        image.seek(446 + index * 16)
        image.write(struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", 0x0E, b"\xfe\xff\xff",
                                numbers[index], numbers[count + index]))
    image.seek(510)
    image.write(b"\x55\xaa")
END

# mtools address of partition $1 in the image
partition_address() {
    echo "${image}@@$(( ${partition_starts[$1]} * sector_size ))"
}

for index in 0 1 2; do
    # mkfs.fat wants the size in 1 KB blocks. -h: the sectors before the partition
    cluster_option=()
    if [ -n "${cluster_sizes[$index]}" ]; then
        cluster_option=(-s "${cluster_sizes[$index]}")
    fi
    mkfs.fat -F 16 ${cluster_option[@]+"${cluster_option[@]}"} -n "${volume_labels[$index]}" -h "${partition_starts[$index]}" \
        --offset "${partition_starts[$index]}" "$image" $(( ${partition_sizes[$index]} / 2 )) \
        > /dev/null 2> >(grep -v "block count mismatch" >&2)    # It sees the whole image after the offset
    folder="$staging/sd${index}"
    if [ -n "$(ls -A "$folder")" ]; then
        mcopy -i "$(partition_address $index)" -s -m "$folder"/* ::/
    fi
done

# Attributes a host folder can not hold
if [ -f "$staging/sd0/test/hidden.txt" ]; then
    mattrib -i "$(partition_address 0)" +h ::/test/hidden.txt
fi

# SD2: nearly full. mdir ends with "N bytes free", with spaces between the
# thousands: the filler takes all but sd2_free_clusters of it
free_bytes=$(mdir -i "$(partition_address 2)" ::/ | sed -n 's/^ *\([0-9 ]*\) bytes free$/\1/p' | tr -d ' ')
filler_bytes=$(( free_bytes - (sd2_free_clusters * sector_size) ))
head -c "$filler_bytes" /dev/zero > "$staging/sd2_filler.bin"
mcopy -i "$(partition_address 2)" "$staging/sd2_filler.bin" ::/FILLER.BIN
rm "$staging/sd2_filler.bin"

echo "Made $image from $staging"
