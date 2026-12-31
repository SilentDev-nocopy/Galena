#!/usr/bin/env bash
# Removes the `galena` symlink created by install.sh. Only a symlink pointing to
# this checkout's build/galena is removed; anything else at that path is kept.
#
# Usage: ./uninstall.sh [--prefix ~/.local] [--purge]
#
#   --prefix   the prefix install.sh was given (default: ~/.local)
#   --purge    also delete this checkout's build/ directory

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$script_dir"
prefix="$HOME/.local"
purge=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --prefix)
            if [ "$#" -lt 2 ]; then
                echo "uninstall.sh: --prefix needs a value" >&2
                exit 2
            fi
            prefix="$2"
            shift 2
            ;;
        --purge) purge=1; shift ;;
        -h|--help)
            sed -n '2,8p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "uninstall.sh: unknown argument: $1" >&2
            exit 2
            ;;
    esac
done

binary="$project_dir/build/galena"
bin_dir="$prefix/bin"
link_path="$bin_dir/galena"

if [ -L "$link_path" ]; then
    target="$(readlink "$link_path")"
    if [ "$target" != "$binary" ]; then
        echo "uninstall.sh: $link_path points to $target, not $binary - leaving it alone" >&2
        exit 1
    fi
    rm -f "$link_path"
    echo "  removed: $link_path"
elif [ -e "$link_path" ]; then
    echo "uninstall.sh: $link_path is not a symlink - leaving it alone" >&2
    exit 1
else
    echo "  already gone: $link_path"
fi

if [ -d "$bin_dir" ] && [ -z "$(ls -A "$bin_dir" 2>/dev/null)" ]; then
    rmdir "$bin_dir" 2>/dev/null && echo "  removed empty directory: $bin_dir"
fi

if [ "$purge" -eq 1 ]; then
    rm -rf "$project_dir/build"
    echo "  removed: $project_dir/build"
else
    echo "kept: $project_dir/build (pass --purge to delete it)"
fi
