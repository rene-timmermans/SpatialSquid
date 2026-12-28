#!/usr/bin/env bash
# Turns a clean archlinux container into SteamOS: Valve's package sources and
# signing keys, with every package at the version SteamOS uses. Run as root.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cp "$here/pacman.conf" /etc/pacman.conf
cp "$here"/keyrings/holo{.gpg,-trusted,-revoked} /usr/share/pacman/keyrings/
pacman-key --init
pacman-key --populate archlinux holo
# Current signing keys first, then move everything to the SteamOS versions.
pacman -Sy --noconfirm --needed archlinux-keyring
pacman -Suu --noconfirm
# A package built against something newer than a Steam Deck has does not start there.
while read -r name baseline; do
    available=$(pacman -Sp --print-format '%n %v' "$name" | sed -n "s/^$name //p")
    [ -n "$available" ] || { echo "SteamOS does not have $name"; exit 1; }
    if [ "$(vercmp "$available" "$baseline")" -gt 0 ]; then
        echo "SteamOS now has $name $available, newer than $baseline: check a Steam Deck and update baseline-versions.txt"
        exit 1
    fi
done <"$here/baseline-versions.txt"
