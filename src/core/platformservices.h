#ifndef PLATFORMSERVICES_H
#define PLATFORMSERVICES_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QMenu;
class QSystemTrayIcon;
class QWidget;

// Платформозависимые возможности: трей, уведомления, сведения о системе.
class PlatformServices : public QObject
{
    Q_OBJECT

public:
    explicit PlatformServices(QWidget *parent);
    ~PlatformServices() override;

    static QString platformName();      // определяется макросами при компиляции
    static QString runtimeInfo();       // сведения о системе во время работы
    static QString pathReport();        // разделители и стандартные расположения
    static QString encodingReport();    // сравнение кодировок
    static QString hotkeyHint();        // отображение стандартных сочетаний

    void initTray();
    bool trayAvailable() const;
    bool notify(const QString &title, const QString &text);

signals:
    void showRequested();
    void quitRequested();
    void logLine(const QString &line);

private:
    bool notifyViaDBus(const QString &title, const QString &text);

    QSystemTrayIcon *m_tray = nullptr;
    QPointer<QMenu> m_trayMenu;
};

#endif // PLATFORMSERVICES_H
