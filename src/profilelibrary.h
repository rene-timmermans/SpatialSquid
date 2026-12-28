// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "sofafile.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QThreadPool>

// The SOFA files in the user's own folder and those installed with the system.
class ProfileLibrary : public QObject
{
    Q_OBJECT
public:
    struct ImportResult {
        QString path; // in the library; empty when it failed
        QString error;
    };

    ProfileLibrary(const QString &userFolder, const QStringList &systemFolders, QObject *parent = nullptr);
    ~ProfileLibrary() override;

    void rescan();
    QStringList paths() const
    {
        return m_paths;
    }
    // Null until the file has been read.
    const SofaInfo *info(const QString &path) const;
    bool isOwn(const QString &path) const;
    QString defaultProfile() const;

    // Copies files to the user's folder, in the background.
    void importFiles(const QStringList &files);
    static ImportResult importFile(const QString &file, const QString &folder);
    // Moves a file of the user to the trash, or reports why it could not.
    bool remove(const QString &path, QString *error);

Q_SIGNALS:
    void changed();
    void infoRead(const QString &path);
    void imported(const QStringList &paths, const QStringList &errors);

private:
    QString m_userFolder;
    QStringList m_systemFolders;
    QStringList m_paths;
    QHash<QString, SofaInfo> m_infos;
    QThreadPool m_pool; // one thread: files can be large
};
