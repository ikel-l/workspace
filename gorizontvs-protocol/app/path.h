#pragma once

#include <QString>
#include <QFileInfo>

class Path
{
public:
    static QString getLogDir();

    static QByteArray readDataFile(QString fileName);
    static void writeCacheFile(QString fileName, QByteArray data);
    static void deleteCacheFile(QString fileName);
    static QFileInfo getCacheFileInfo(QString fileName);

    // Only safe to use directly for Qt classes
    static QString getDataFilePath(QString fileName);

    static void initialize(bool portable);

    // Logs stay in the standard location, cache goes to <profileDir>/cache
    static void initializeProfile(const QString& profileDir);

private:
    static QString s_CacheDir;
    static QString s_LogDir;
};
