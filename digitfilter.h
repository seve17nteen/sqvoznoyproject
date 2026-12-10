#pragma once

#include <QObject>
#include <QString>

class DigitFilter : public QObject
{
    Q_OBJECT

public:
    explicit DigitFilter(QObject *parent = nullptr, const QString &separators = {});

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void inputBlocked(const QString &reason);

private:
    bool allows(const QString &text) const;
    QString m_separators;
};

class FindShortcut : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void requested();
};
