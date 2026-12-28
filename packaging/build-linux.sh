#!/usr/bin/env bash
# Builds and tests one native package in a clean container, as root:
#   packaging/build-linux.sh debian|ubuntu|fedora|arch|steamos VERSION
# Expects spatialsquid-VERSION.tar.gz in the current directory and leaves the
# package in ./packages.
set -euo pipefail
family=$1
version=$2
work=$PWD
source_dir=$(cd "$(dirname "$0")/.." && pwd)
export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}
mkdir -p "$work/packages"

# The sound tests skip themselves when a program is missing; here everything
# is installed, so a skipped test means a broken build environment.
check_log() {
    grep -q '100% tests passed' "$1"
    # Only the lines of ctest: pacman and makepkg also report things as skipped.
    if grep -E 'Test +#[0-9]+:.*\*\*\*(Skipped|Not Run)' "$1"; then
        echo "a test was skipped"; exit 1
    fi
}

case $family in
debian|ubuntu)
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends build-essential devscripts equivs >/dev/null
    mkdir /build
    cp "spatialsquid-$version.tar.gz" "/build/spatialsquid_$version.orig.tar.gz"
    tar xzf "spatialsquid-$version.tar.gz" -C /build
    cd "/build/spatialsquid-$version"
    cp -r packaging/debian debian
    mk-build-deps --install --remove --tool 'apt-get -y -qq --no-install-recommends' debian/control >/dev/null
    dpkg-buildpackage -us -uc -b 2>&1 | tee /build/build.log
    check_log /build/build.log
    . /etc/os-release
    cp "/build/spatialsquid_$version-1_amd64.deb" "$work/packages/spatialsquid_$version-1.$ID${VERSION_ID}_amd64.deb"
    ;;
fedora)
    dnf -y -q install rpm-build 'dnf-command(builddep)' >/dev/null
    mkdir -p ~/rpmbuild/SOURCES
    cp "spatialsquid-$version.tar.gz" ~/rpmbuild/SOURCES/
    dnf -y -q builddep "$source_dir/packaging/fedora/spatialsquid.spec" >/dev/null
    rpmbuild -bb "$source_dir/packaging/fedora/spatialsquid.spec" 2>&1 | tee /tmp/build.log
    check_log /tmp/build.log
    find ~/rpmbuild/RPMS -name "spatialsquid-$version-*.rpm" -exec cp {} "$work/packages/" \;
    ;;
arch|steamos)
    if [ "$family" = steamos ]; then bash "$source_dir/packaging/steamos/prepare.sh"; else pacman -Syu --noconfirm >/dev/null; fi
    pacman -S --noconfirm --needed base-devel >/dev/null
    useradd -m builder
    echo 'builder ALL=(ALL) NOPASSWD: ALL' >/etc/sudoers.d/builder
    cp "$source_dir/packaging/arch/PKGBUILD" "spatialsquid-$version.tar.gz" /home/builder/
    chown -R builder: /home/builder
    echo 'OPTIONS+=(!debug)' >/home/builder/.makepkg.conf
    su builder -c 'cd && makepkg --syncdeps --noconfirm' 2>&1 | tee /tmp/build.log
    check_log /tmp/build.log
    package=$(ls /home/builder/spatialsquid-"$version"-*.pkg.tar.zst)
    pacman -Qip "$package" | grep -E 'qt6-base>=6\.[0-9]+'
    # The packages for Arch and SteamOS differ, so the name says which one it is.
    cp "$package" "$work/packages/spatialsquid-$family-${package##*/spatialsquid-}"
    ;;
*) echo "unknown family $family"; exit 1 ;;
esac
ls -l "$work/packages"
