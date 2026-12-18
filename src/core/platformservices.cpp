#include "platformservices.h"

#include <QAction>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QLocale>
#include <QMenu>
#include <QStandardPaths>
#include <QSysInfo>
#include <QSystemTrayIcon>

#if defined(Q_OS_LINUX) && defined(USE_DBUS_NOTIFICATIONS)
#include <QDBusConnection>
#include <QDBusMessage>
#endif

namespace {
#if defined(Q_OS_WIN)
constexpr int TRAY_TIMEOUT_MS = 5000;
#endif
#if defined(Q_OS_LINUX) && defined(USE_DBUS_NOTIFICATIONS)
constexpr int DBUS_REPLY_TIMEOUT_MS = 800;
#endif
}

PlatformServices::PlatformServices(QWidget *parent)
    : QObject(parent)
{
}

PlatformServices::~PlatformServices()
{
    if (m_tray)
        m_tray->setContextMenu(nullptr);
    // The main window owns the menu; QPointer covers either teardown order.
    delete m_trayMenu.data();
}

QString PlatformServices::platformName()
{
    // Узкие случаи проверяются раньше широких: семейство Unix определено
    // и на Linux, и на macOS.
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macOS");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("Linux");
#elif defined(Q_OS_UNIX)
    return QStringLiteral("другая Unix-система");
#else
    return QStringLiteral("неизвестная платформа");
#endif
}

QString PlatformServices::runtimeInfo()
{
    return QStringLiteral(
        "Система: %1\nЯдро: %2, версия %3\nАрхитектура: %4\nВерсия Qt: %5")
        .arg(QSysInfo::prettyProductName(),
             QSysInfo::kernelType(),
             QSysInfo::kernelVersion(),
             QSysInfo::currentCpuArchitecture(),
             QString::fromLatin1(qVersion()));
}

QString PlatformServices::pathReport()
{
    QStringList lines;
    lines << QStringLiteral("Разделитель каталога: %1").arg(QDir::separator());
    lines << QStringLiteral("Путь в виде системы: %1")
                 .arg(QDir::toNativeSeparators(QStringLiteral("папка/подпапка/файл.txt")));
    lines << QStringLiteral("Путь в универсальном виде: %1")
                 .arg(QDir::fromNativeSeparators(
                     QDir::toNativeSeparators(QStringLiteral("папка/подпапка/файл.txt"))));
    lines << QStringLiteral("Данные приложения: %1")
                 .arg(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    lines << QStringLiteral("Конфигурация: %1")
                 .arg(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    lines << QStringLiteral("Временные файлы: %1")
                 .arg(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    lines << QStringLiteral("Документы: %1")
                 .arg(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    return lines.join(QLatin1Char('\n'));
}

QString PlatformServices::encodingReport()
{
    const QString sample = QStringLiteral("Проверка кодировки: ёж, номер 5");
    const QByteArray utf8 = sample.toUtf8();
    const QByteArray local = sample.toLocal8Bit();

    QStringList lines;
    lines << QStringLiteral("Исходная строка: %1").arg(sample);
    lines << QStringLiteral("Байт в UTF-8: %1").arg(utf8.size());
    lines << QStringLiteral("Байт в локальной кодировке: %1").arg(local.size());
    lines << QStringLiteral("Обратное чтение из UTF-8: %1").arg(QString::fromUtf8(utf8));
    lines << QStringLiteral("Обратное чтение из локальной: %1").arg(QString::fromLocal8Bit(local));
    lines << QStringLiteral("Системная локаль: %1").arg(QLocale::system().name());
    lines << QStringLiteral("Внутри программы строки не зависят от платформы; "
                            "кодировку задают явно на границах: файл, консоль, внешний обмен.");
    return lines.join(QLatin1Char('\n'));
}

QString PlatformServices::hotkeyHint()
{
    const QString save =
QKeySequence(QKeySequence::Save).toString(QKeySequence::NativeText);
    const QString toggle = QKeySequence(QKeyCombination(Qt::ControlModifier, Qt::Key_T))
        .toString(QKeySequence::NativeText);

#if defined(Q_OS_MACOS)
    const QString note = QStringLiteral("macOS: стандартные сочетания отображаются с Cmd");
#elif defined(Q_OS_WIN)
    const QString note = QStringLiteral("Windows: стандартные сочетания отображаются с Ctrl");
#else
    const QString note = QStringLiteral("Linux: стандартные сочетания отображаются с Ctrl");
#endif

    return QStringLiteral("Сохранить: %1 | Трей: %2 | Справка: F1 | %3").arg(save, toggle, note);
}

void PlatformServices::initTray()
{
    // Проверка во время работы: трей может отсутствовать в сессии,
    // даже если поддержка собрана.
    if (m_tray)
        return;
    auto *owner = qobject_cast<QWidget *>(parent());
    if (!owner || !QSystemTrayIcon::isSystemTrayAvailable()) {
        emit logLine(QStringLiteral("Трей недоступен в этой сессии: уведомления и сворачивание "
                                    "пойдут запасным путём"));
        return;
    }

    m_tray = new QSystemTrayIcon(QIcon(QStringLiteral(":/icons/app.svg")), this);
    m_trayMenu = new QMenu(owner);
    QAction *showAction = m_trayMenu->addAction(QStringLiteral("Показать окно"));
    QAction *noteAction = m_trayMenu->addAction(QStringLiteral("Проверочное уведомление"));
    QAction *quitAction = m_trayMenu->addAction(QStringLiteral("Выход"));

    connect(showAction, &QAction::triggered, this,
&PlatformServices::showRequested);
    connect(noteAction, &QAction::triggered, this, [this] {
        notify(QGuiApplication::applicationDisplayName(), QStringLiteral("Уведомление из системного трея"));
    });
    connect(quitAction, &QAction::triggered, this,
&PlatformServices::quitRequested);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason ==
QSystemTrayIcon::DoubleClick)
            emit showRequested();
    });

    m_tray->setContextMenu(m_trayMenu.data());
    m_tray->show();
    emit logLine(QStringLiteral("Системный трей инициализирован"));
}

bool PlatformServices::trayAvailable() const
{
    return m_tray != nullptr;
}

bool PlatformServices::notify(const QString &title, const QString &text)
{
#if defined(Q_OS_WIN)
    if (m_tray && QSystemTrayIcon::supportsMessages()) {
        m_tray->showMessage(title, text, m_tray->icon(), TRAY_TIMEOUT_MS);
        emit logLine(QStringLiteral("Уведомление показано через системный трей"));
        return true;
    }
#elif defined(Q_OS_LINUX)
    if (notifyViaDBus(title, text)) {
        emit logLine(QStringLiteral("Уведомление отправлено через шину рабочего стола"));
        return true;
    }
#endif

    // Запасной путь для всех платформ: консоль и журнал приложения.
    qInfo().noquote() << QStringLiteral("[УВЕДОМЛЕНИЕ] %1: %2").arg(title, text);
    emit logLine(QStringLiteral("Уведомление выведено в консоль: трей или шина недоступны"));
    return false;
}

// Use the freedesktop notification service; an error triggers the caller fallback.
bool PlatformServices::notifyViaDBus(const QString &title, const QString &text)
{
#if defined(Q_OS_LINUX) && defined(USE_DBUS_NOTIFICATIONS)
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify"));

    QVariantList arguments;
    arguments << QGuiApplication::applicationDisplayName()
              << 0u
              << QString()
              << title
              << text
              << QStringList()
              << QVariantMap()
              << -1;
    message.setArguments(arguments);

    const QDBusMessage reply = QDBusConnection::sessionBus().call(message, QDBus::Block, DBUS_REPLY_TIMEOUT_MS);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        emit logLine(QStringLiteral("Шина рабочего стола ответила ошибкой: %1")
                     .arg(reply.errorMessage()));
        return false;
    }
    return true;
#else
    Q_UNUSED(title)
    Q_UNUSED(text)
    return false;
#endif
}
