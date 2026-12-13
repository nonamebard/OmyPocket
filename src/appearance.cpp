#include "appearance.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

Appearance::Appearance(const QString &path, QObject *parent)
    : QObject(parent),
      m_path(path.isEmpty() ? QDir::homePath() + QStringLiteral("/.config/omypocket/theme") : path)
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    if (QString::fromUtf8(file.readAll()).trimmed() == QLatin1String("light"))
        m_dark = false;
}

void Appearance::setDark(bool dark)
{
    if (m_dark == dark)
        return;
    m_dark = dark;
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(dark ? "dark\n" : "light\n");
        file.commit();
    }
    emit darkChanged();
}
