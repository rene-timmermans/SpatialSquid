#!/usr/bin/env bash
# Installs a package in a clean container, starts the application and removes
# it again: test-linux.sh debian|fedora|arch|steamos VERSION, in the package's folder.
set -euo pipefail
family=$1
version=$2
case $family in
debian)
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    . /etc/os-release
    apt-get install -y -qq --no-install-recommends "./spatialsquid_$version-1.$ID${VERSION_ID}_amd64.deb" >/dev/null
    remove() { apt-get remove -y -qq spatialsquid >/dev/null; } ;;
fedora)
    dnf -y -q install --setopt=install_weak_deps=False ./spatialsquid-"$version"-*.rpm >/dev/null
    remove() { dnf -y -q remove spatialsquid >/dev/null; } ;;
arch|steamos)
    if [ "$family" = steamos ]; then bash "$(dirname "$0")/steamos/prepare.sh"; else pacman -Syu --noconfirm >/dev/null; fi
    pacman -U --noconfirm ./spatialsquid-"$family-$version"-*.pkg.tar.zst >/dev/null
    remove() { pacman -R --noconfirm spatialsquid >/dev/null; } ;;
esac

export QT_QPA_PLATFORM=offscreen LC_ALL=C.UTF-8
[[ $(spatialsquid --version) == *"$version" ]]
# Without these parts PipeWire creates a device that stays silent.
for part in 'libspa-filter-graph-plugin-sofa.so' 'libpipewire-module-filter-chain.so'; do
    [ -n "$(find /usr/lib /usr/lib64 -name "$part" -print -quit)" ] || { echo "missing: $part"; exit 1; }
done
for program in pipewire wireplumber pw-dump pw-cli pw-metadata pw-play systemctl; do
    command -v "$program" >/dev/null || { echo "missing: $program"; exit 1; }
done
[ -e /usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa ]
# Container images of Fedora leave translations out when installing.
case $family in
debian) dpkg -L spatialsquid ;;
fedora) rpm -ql spatialsquid ;;
arch|steamos) pacman -Qlq spatialsquid ;;
esac | grep '/nl/LC_MESSAGES/spatialsquid.mo$' >/dev/null
code=0
timeout 5 spatialsquid /usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa || code=$?
[ $code = 124 ] || { echo "the application stopped by itself with code $code"; exit 1; }
[ -s ~/.local/share/spatialsquid/profiles/MIT_KEMAR_normal_pinna.sofa ]
remove
! command -v spatialsquid
echo "installed, started and removed"
