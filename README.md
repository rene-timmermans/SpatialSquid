# SpatialSquid

**Nederlands** · [English](README.en.md)

<img src="icons/256-apps-com.infodatek.spatialsquid.png" width="64" alt="SpatialSquid-icoon">

Ruimtelijk geluid voor je hoofdtelefoon op Linux (KDE Plasma). Beheer AES69-profielen (SOFA), zet virtuele
luidsprekers om je hoofd en laat al het geluid van je computer daardoor klinken.

![De profielen, met de gemeten richtingen en wat elk oor hoort](docs/screenshots/profiles.png)

[Luidsprekers](docs/screenshots/speakers.png)

## Wat het kan

**Profielen**
- SOFA-bestanden importeren via het menu, door ze naar het venster te slepen of door ze te openen. Elk bestand
  wordt eerst gecontroleerd.
- Per profiel zie je bij wie het gemeten is, de licentie, alle gemeten richtingen en wat elk oor vanuit een
  richting hoort.
- Vooraf luisteren: ruis die één keer om je hoofd draait, zonder iets aan je geluid te veranderen.

**Luidsprekers**
- Stereo, 5.1, 7.1 en 7.1.4 met hoogte.
- Sleep luidsprekers op hun plek terwijl het geluid speelt, links en rechts samen of apart, met een eigen
  niveau per luidspreker.

**Opstellingen**
- Bewaar combinaties van profiel, luidsprekers en hoofdtelefoon, bijvoorbeeld voor muziek en voor films, en
  wissel ertussen.

**Weergave**
- Al het geluid via SpatialSquid, of per programma kiezen in de volume-instellingen van Plasma.
- Blijft werken als het venster dicht is, en kan bij het aanmelden vanzelf starten.

## Installeren

### Linux

Download het pakket voor jouw distributie bij de nieuwste [release](https://github.com/rene-timmermans/SpatialSquid/releases/latest). Voer het
installatiecommando uit in de downloadmap en vervang `<versie>` door het versienummer op het pakket.
De pakketbeheerder installeert PipeWire, Qt, KDE Frameworks en de andere benodigde onderdelen.

| Distributie | Installeren | Verwijderen |
|---|---|---|
| Arch Linux | `sudo pacman -U ./spatialsquid-arch-<versie>-1-x86_64.pkg.tar.zst` | `sudo pacman -R spatialsquid` |
| SteamOS 3.9 (Steam Deck) | `sudo pacman -U ./spatialsquid-steamos-<versie>-1-x86_64.pkg.tar.zst` | `sudo pacman -R spatialsquid` |
| Debian 13 | `sudo apt install ./spatialsquid_<versie>-1.debian13_amd64.deb` | `sudo apt remove spatialsquid` |
| Ubuntu 26.04 | `sudo apt install ./spatialsquid_<versie>-1.ubuntu26.04_amd64.deb` | `sudo apt remove spatialsquid` |
| Fedora 45 | `sudo dnf install ./spatialsquid-<versie>-1.fc45.x86_64.rpm` | `sudo dnf remove spatialsquid` |

SteamOS heeft een eigen pakket; het Arch-pakket werkt daar niet. Zet het systeem eerst op beschrijfbaar met
`sudo steamos-readonly disable`. Na een update van SteamOS kan het nodig zijn SpatialSquid opnieuw te installeren.

Je geluid moet via PipeWire en WirePlumber lopen, zoals standaard is bij recente versies van KDE Plasma. Op Ubuntu is
de pakketbron *universe* nodig. Eén profiel is inbegrepen; meer vind je via `Profiel → Profielen zoeken op internet`.

Zet SpatialSquid uit voordat je het verwijdert. Je gegevens staan in `~/.local/share/spatialsquid`, de dienst in
`~/.config/systemd/user/spatialsquid.service`.

## Taal

Nederlands en Engels, te kiezen via `Instellingen → Taal`.

## Wat er nieuw is

**[0.1.1](https://github.com/rene-timmermans/SpatialSquid/releases/tag/v0.1.1)** Nu ook voor de Steam Deck, met een eigen pakket voor SteamOS.

**[0.1.0](https://github.com/rene-timmermans/SpatialSquid/releases/tag/v0.1.0)** De eerste versie.

[Alle releases](https://github.com/rene-timmermans/SpatialSquid/releases)

## Licentie

GPL-3.0-or-later, zie [LICENSE](LICENSE).
