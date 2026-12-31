#!/bin/bash
#
# Send files to the current directory of the new kernel's shell, by
# starting rx there. Files that are not found are looked for in build/:
#
#   tools/tx.sh [-u] <file...>
#   TX_DEVICE=/tmp/emuse-uart tools/tx.sh <file...>      (the emulator)
#
# The files keep their dates. With -u only files newer than those on the
# SBC are sent, one at a time: rx can not skip a file, only cancel.
#
# Unlike up.sh it has to read the SBC's answers, so picocom can not have
# the port open at the same time. Close it, or start it with
# --send-cmd tools/tx.sh: then Ctrl-A Ctrl-S sends the files you type.

device="${TX_DEVICE:-/dev/tty68k}"

if [ "$1" = "-u" ]; then
    only_newer=1
    shift
fi
if [ $# -eq 0 ]; then
    echo "Usage: $0 [-u] <file...>" >&2
    exit 1
fi

files=()
for name in "$@"; do
    file="${name/#\~\//$HOME/}"         # Picocom leaves ~/ as it is: there is no shell to expand it
    [ -f "$file" ] || file="build/$name"
    if [ ! -f "$file" ]; then
        echo "$name: not found" >&2
        exit 1
    fi
    files+=("$file")
done

# lrzsz has other names on other systems
sender=$(command -v lrzsz-sb || command -v lsb || command -v sb) || { echo "lrzsz is not installed" >&2; exit 1; }

if [ "$(ps -o comm= -p $PPID)" = "picocom" ]; then
    from_picocom=1              # Standard input and output are the port already
elif pgrep -f "picocom.*$device" > /dev/null; then
    echo "picocom has $device open: close it, or send from it (see the start of $0)" >&2
    exit 1
else
    exec < "$device" > "$device" || exit 1
    stty 115200 raw -echo crtscts
fi

# YMODEM sends dates in UTC, and the SBC has local time: send copies, with
# the local time as their date. Each in its own directory: two files can
# have the same name
copies=$(mktemp -d) || exit 1
trap 'rm -rf "$copies"' EXIT
for i in "${!files[@]}"; do
    mkdir "$copies/$i"
    copy="$copies/$i/$(basename "${files[$i]}")"
    cp "${files[$i]}" "$copy"
    touch -d "$(date -r "${files[$i]}" '+%Y-%m-%dT%H:%M:%SZ')" "$copy"
    files[$i]="$copy"
done

# Start rx with $1 and send the other arguments
send() {
    printf 'rx%s\r' "$1"
    shift
    sleep 0.5
    # --ymodem: under the name lrzsz-sb it would use ZMODEM. -k: blocks of 1024 bytes
    "$sender" --ymodem -k "$@"
}

# What rx says when it is done, and the prompt after it
show_result() {
    timeout 1.5 cat >&2
    echo >&2
}

if [ -n "$only_newer" ]; then
    # A file that is skipped looks like a failure here: rx says which it was
    for i in "${!files[@]}"; do
        [ "$i" -eq 0 ] || show_result
        send " -u" "${files[$i]}"
        status=$?
    done
else
    send "" "${files[@]}"
    status=$?
fi

if [ -z "$from_picocom" ]; then
    show_result                 # Picocom shows the last one by itself
fi
exit $status
