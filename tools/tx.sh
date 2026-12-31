#!/bin/bash
#
# Send files to the current directory of the new kernel's shell, by
# starting rx there. Files that are not found are looked for in build/:
#
#   tools/tx.sh <file...>
#   TX_DEVICE=/tmp/emuse-uart tools/tx.sh <file...>      (the emulator)
#
# Unlike up.sh it has to read the SBC's answers, so picocom can not have
# the port open at the same time. Close it, or start it with
# --send-cmd tools/tx.sh: then Ctrl-A Ctrl-S sends the files you type.

device="${TX_DEVICE:-/dev/tty68k}"

if [ $# -eq 0 ]; then
    echo "Usage: $0 <file...>" >&2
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

printf 'rx\r'
sleep 0.5

# --ymodem: under the name lrzsz-sb it would use ZMODEM. -k: blocks of 1024 bytes
"$sender" --ymodem -k "${files[@]}"
status=$?

if [ -z "$from_picocom" ]; then
    timeout 1.5 cat >&2         # What rx says when it is done. Picocom shows it by itself
    echo >&2
fi
exit $status
