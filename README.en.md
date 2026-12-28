# SpatialSquid

[Nederlands](README.md) · **English**

<img src="icons/256-apps-com.infodatek.spatialsquid.png" width="64" alt="SpatialSquid icon">

Spatial sound for your headphones on Linux (KDE Plasma). Manage AES69 (SOFA) profiles, place virtual speakers
around your head and play all the sound of your computer through them.

![The profiles, with the measured directions and what each ear hears](docs/screenshots/profiles.png)

[Speakers](docs/screenshots/speakers.png)

## What it does

**Profiles**
- Import SOFA files from the menu, by dropping them on the window or by opening them. Every file is checked first.
- See who a profile was measured on, its license, all measured directions and what each ear hears from a direction.
- Listen first: noise that circles once around your head, without changing anything about your sound.

**Speakers**
- Stereo, 5.1, 7.1 and 7.1.4 with height.
- Drag speakers into place while the sound plays, left and right together or apart, with a level per speaker.

**Setups**
- Keep combinations of profile, speakers and headphones, for instance for music and for movies, and switch between them.

**Playback**
- All sound through SpatialSquid, or choose per program in the volume settings of Plasma.
- Keeps working when the window is closed, and can start at login.

## Installation

### Linux

Download the package for your distribution from the latest [release](https://github.com/rene-timmermans/SpatialSquid/releases/latest). Run the
installation command in the download folder and replace `<version>` with the version number on the package.
The package manager installs PipeWire, Qt, KDE Frameworks and the other parts it needs.

| Distribution | Install | Remove |
|---|---|---|
| Arch Linux | `sudo pacman -U ./spatialsquid-arch-<version>-1-x86_64.pkg.tar.zst` | `sudo pacman -R spatialsquid` |
| SteamOS 3.9 (Steam Deck) | `sudo pacman -U ./spatialsquid-steamos-<version>-1-x86_64.pkg.tar.zst` | `sudo pacman -R spatialsquid` |
| Debian 13 | `sudo apt install ./spatialsquid_<version>-1.debian13_amd64.deb` | `sudo apt remove spatialsquid` |
| Ubuntu 26.04 | `sudo apt install ./spatialsquid_<version>-1.ubuntu26.04_amd64.deb` | `sudo apt remove spatialsquid` |
| Fedora 45 | `sudo dnf install ./spatialsquid-<version>-1.fc45.x86_64.rpm` | `sudo dnf remove spatialsquid` |

SteamOS has its own package; the Arch package does not work there. Make the system writable first with
`sudo steamos-readonly disable`. After a SteamOS update you may have to install SpatialSquid again.

Your sound has to go through PipeWire and WirePlumber, which is the default in recent versions of KDE Plasma. Ubuntu
needs the *universe* package source. One profile is included; find more with `Profile → Find Profiles Online`.

Turn SpatialSquid off before you remove it. Your data is in `~/.local/share/spatialsquid`, the service in
`~/.config/systemd/user/spatialsquid.service`.

## Language

English and Dutch, in `Settings → Language`.

## What's new

**[0.1.1](https://github.com/rene-timmermans/SpatialSquid/releases/tag/v0.1.1)** Now for the Steam Deck too, with its own package for SteamOS.

**[0.1.0](https://github.com/rene-timmermans/SpatialSquid/releases/tag/v0.1.0)** The first version.

[All releases](https://github.com/rene-timmermans/SpatialSquid/releases)

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
