// SPDX-License-Identifier: GPL-3.0-or-later
#include "profilelibrary.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
bool sameContents(const QString &a, const QString &b)
{
    QFile fa(a);
    QFile fb(b);
    if (!fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly) || fa.size() != fb.size()) {
        return false;
    }
    constexpr qint64 Chunk = 1 << 20;
    while (!fa.atEnd()) {
        const QByteArray block = fa.read(Chunk);
        if (block.isEmpty() || block != fb.read(Chunk)) {
            return false;
        }
    }
    return true;
}
}

ProfileLibrary::ProfileLibrary(const QString &userFolder, const QStringList &systemFolders, QObject *parent)
    : QObject(parent)
    , m_userFolder(userFolder)
    , m_systemFolders(systemFolders)
{
    m_pool.setMaxThreadCount(1);
}

ProfileLibrary::~ProfileLibrary()
{
    m_pool.clear();
    m_pool.waitForDone();
}

void ProfileLibrary::rescan()
{
    m_paths.clear();
    QSet<QString> seen; // the same file can have several names
    for (const QString &folder : QStringList{m_userFolder} + m_systemFolders) {
        const auto files = QDir(folder).entryInfoList({u"*.sofa"_s}, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &f : files) {
            const QString real = f.canonicalFilePath();
            if (!seen.contains(real)) {
                seen.insert(real);
                // A link such as default.sofa says less than the name it points to.
                m_paths.append(real);
            }
        }
    }
    m_infos.removeIf([this](const std::pair<const QString &, SofaInfo &> &entry) {
        return !m_paths.contains(entry.first);
    });
    Q_EMIT changed();
    for (const QString &path : std::as_const(m_paths)) {
        if (!m_infos.contains(path)) {
            m_pool.start([this, path] {
                const SofaInfo info = Sofa::readInfo(path);
                QMetaObject::invokeMethod(this, [this, info] {
                    if (m_paths.contains(info.path)) {
                        m_infos.insert(info.path, info);
                        Q_EMIT infoRead(info.path);
                    }
                });
            });
        }
    }
}

const SofaInfo *ProfileLibrary::info(const QString &path) const
{
    const auto it = m_infos.constFind(path);
    return it == m_infos.constEnd() ? nullptr : &*it;
}

bool ProfileLibrary::isOwn(const QString &path) const
{
    return QFileInfo(path).absolutePath() == QFileInfo(m_userFolder).absoluteFilePath();
}

QString ProfileLibrary::defaultProfile() const
{
    for (const QString &path : m_paths) {
        if (path.endsWith("/MIT_KEMAR_normal_pinna.sofa"_L1) || path.endsWith("/default.sofa"_L1)) {
            return path;
        }
    }
    return m_paths.value(0);
}

ProfileLibrary::ImportResult ProfileLibrary::importFile(const QString &file, const QString &folder)
{
    const QFileInfo source(file);
    if (!source.isFile()) {
        return {{}, i18n("%1: this is not a file.", file)};
    }
    const SofaInfo info = Sofa::readInfo(file);
    if (!info.isValid()) {
        return {{}, u"%1: %2"_s.arg(source.fileName(), info.error)};
    }
    if (!QDir().mkpath(folder)) {
        return {{}, i18n("The folder %1 cannot be created.", folder)};
    }
    const QString base = source.completeBaseName();
    for (int i = 1; i < 1000; ++i) {
        const QString target = folder + u'/' + base + (i == 1 ? QString() : u" (%1)"_s.arg(i)) + u".sofa"_s;
        if (QFile::exists(target)) {
            if (sameContents(file, target)) {
                return {target, {}};
            }
            continue;
        }
        QFile f(file);
        if (!f.copy(target)) {
            return {{}, u"%1: %2"_s.arg(source.fileName(), f.errorString())};
        }
        QFile::setPermissions(target, QFile::permissions(target) | QFile::ReadOwner | QFile::WriteOwner);
        return {target, {}};
    }
    return {{}, i18n("%1: there are too many files with this name.", source.fileName())};
}

void ProfileLibrary::importFiles(const QStringList &files)
{
    m_pool.start([this, files, folder = m_userFolder] {
        QStringList paths;
        QStringList errors;
        for (const QString &file : files) {
            const ImportResult r = importFile(file, folder);
            (r.error.isEmpty() ? paths : errors).append(r.error.isEmpty() ? r.path : r.error);
        }
        QMetaObject::invokeMethod(this, [this, paths, errors] {
            rescan();
            Q_EMIT imported(paths, errors);
        });
    });
}

bool ProfileLibrary::remove(const QString &path, QString *error)
{
    if (!isOwn(path)) {
        *error = i18n("This profile is part of the system.");
        return false;
    }
    QFile f(path);
    if (!f.moveToTrash()) {
        *error = f.errorString();
        return false;
    }
    rescan();
    return true;
}
