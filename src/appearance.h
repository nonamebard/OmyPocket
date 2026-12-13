#pragma once

#include <QObject>
#include <QString>

class Appearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)

public:
    explicit Appearance(const QString &path = {}, QObject *parent = nullptr);

    bool dark() const { return m_dark; }
    void setDark(bool dark);

signals:
    void darkChanged();

private:
    QString m_path;
    bool m_dark = true;
};
