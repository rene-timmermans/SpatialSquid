Name:           spatialsquid
Version:        0.1.1
Release:        1%{?dist}
Summary:        Spatial sound for headphones with AES69 (SOFA) profiles
License:        GPL-3.0-or-later
URL:            https://github.com/rene-timmermans/SpatialSquid
# Created by the release workflow.
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  extra-cmake-modules >= 6.11
BuildRequires:  cmake(Qt6Core) >= 6.8
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  cmake(KF6Config) >= 6.11
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6XmlGui)
BuildRequires:  cmake(KF6ConfigWidgets)
BuildRequires:  cmake(KF6WidgetsAddons)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6Crash)
BuildRequires:  pkgconfig(libmysofa)
BuildRequires:  desktop-file-utils
BuildRequires:  gettext
BuildRequires:  appstream
# For the tests.
BuildRequires:  python3
BuildRequires:  mysofa
BuildRequires:  pipewire
BuildRequires:  pipewire-utils
BuildRequires:  pipewire-module-filter-chain-sofa
BuildRequires:  wireplumber

# The default profile.
Requires:       mysofa
Requires:       pipewire
Requires:       pipewire-utils
Requires:       pipewire-module-filter-chain-sofa
Requires:       wireplumber
Requires:       systemd
Requires:       hicolor-icon-theme
Requires:       shared-mime-info
Requires:       desktop-file-utils
Recommends:     breeze-icon-theme
Recommends:     plasma-breeze

%description
SpatialSquid manages AES69 (SOFA) profiles, places virtual speakers around
your head and plays all sound through them with PipeWire. Built with KDE
Frameworks 6.

%prep
%autosetup

%build
%cmake -G Ninja -DBUILD_TESTING=ON
%cmake_build

%install
%cmake_install
%find_lang %{name}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/com.infodatek.spatialsquid.desktop
appstreamcli validate --no-net %{buildroot}%{_metainfodir}/com.infodatek.spatialsquid.metainfo.xml
%ctest

%files -f %{name}.lang
%license LICENSE
%doc README.md CHANGELOG.md
%{_bindir}/spatialsquid
%{_datadir}/applications/com.infodatek.spatialsquid.desktop
%{_metainfodir}/com.infodatek.spatialsquid.metainfo.xml
%{_datadir}/mime/packages/com.infodatek.spatialsquid.xml
%{_datadir}/icons/hicolor/*/apps/com.infodatek.spatialsquid.*

%changelog
* Mon Dec 28 2026 René Timmermans <rene.timmermans@gmail.com> - 0.1.1-1
- Package for SteamOS, see CHANGELOG.md

* Mon Dec 28 2026 René Timmermans <rene.timmermans@gmail.com> - 0.1.0-1
- First release, see CHANGELOG.md
