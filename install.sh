#!/usr/bin/env bash
# Builds the Galena PC binary and links it into ~/.local/bin as `galena`, so
# programs can be run from any directory by typing `galena <program.resy>`.
#
# Usage: ./install.sh [--prefix ~/.local]
#
# The link always points at build/galena, so rebuilding updates the CLI
# automatically -- there is no copied binary to go stale.

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$script_dir"
prefix="$HOME/.local"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --prefix)
            if [ "$#" -lt 2 ]; then
                echo "install.sh: --prefix needs a value" >&2
                exit 2
            fi
            prefix="$2"
            shift 2
            ;;
        -h|--help)
            sed -n '2,8p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "install.sh: unknown argument: $1" >&2
            exit 2
            ;;
    esac
done

binary="$project_dir/build/galena"
bin_dir="$prefix/bin"
link_path="$bin_dir/galena"

make -C "$project_dir" -j4
if [ ! -x "$binary" ]; then
    echo "install.sh: build succeeded but $binary is not executable" >&2
    exit 1
fi

mkdir -p "$bin_dir"
ln -sfn "$binary" "$link_path"
echo "  linked: $link_path -> $binary"

case ":$PATH:" in
    *":$bin_dir:"*) ;;
    *) echo "note: $bin_dir is not on PATH; add export PATH=\"$bin_dir:\$PATH\" to your shell profile" ;;
esac

"$link_path" --version
