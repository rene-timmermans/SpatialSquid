// SPDX-License-Identifier: GPL-3.0-or-later
#include "language.h"
#include "mainwindow.h"
#include "spatialsquid_version.h"

#include <KAboutData>
#include <KCrash>
#include <KIconTheme>
#include <KLocalizedString>
#include <KStyleManager>

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    // The language choice must be in the environment before KDE Frameworks and
    // Qt load their catalogs, which happens while QApplication is constructed.
    Language::apply();
    // Breeze icons and style also when running outside a Plasma session.
    KIconTheme::initTheme();
    QApplication app(argc, argv);
    KStyleManager::initStyle();
    KLocalizedString::setApplicationDomain("spatialsquid");
    // Running from the build tree: use the catalogs compiled next to the binary.
    const QString buildLocale = QCoreApplication::applicationDirPath() + u"/../locale"_s;
    if (QDir(buildLocale).exists()) {
        KLocalizedString::addDomainLocaleDir("spatialsquid", QDir(buildLocale).canonicalPath());
    }

    KAboutData about(u"spatialsquid"_s,
                     i18n("SpatialSquid"),
                     QStringLiteral(SPATIALSQUID_VERSION_STRING),
                     i18n("Spatial sound for headphones with AES69 (SOFA) profiles"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 Infodatek"));
    about.setDesktopFileName(u"com.infodatek.spatialsquid"_s);
    const QIcon appIcon = QIcon::fromTheme(u"com.infodatek.spatialsquid"_s, QIcon(u":/icons/spatialsquid.png"_s));
    about.setProgramLogo(appIcon);
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(appIcon);
    KCrash::initialize();

    QCommandLineParser parser;
    parser.addPositionalArgument(u"profiles"_s, i18n("SOFA files to import"), u"[file.sofa…]"_s);
    about.setupCommandLine(&parser);
    parser.process(app);
    about.processCommandLine(&parser);

    auto *window = new MainWindow({});
    window->show();
    QStringList files;
    const auto arguments = parser.positionalArguments();
    for (const QString &a : arguments) {
        files << QFileInfo(a).absoluteFilePath();
    }
    window->importFiles(files);
    return app.exec();
}
