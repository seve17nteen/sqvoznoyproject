#include "sleepshare.h"
#include "sleepstorage.h"
#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QElapsedTimer>
#include <QLabel>
#include <QNetworkProxy>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QtEndian>
#include <functional>

static bool until(const std::function<bool()> &condition, int timeout = 2500)
{
    QElapsedTimer elapsed;
    elapsed.start();
    do {
        QApplication::processEvents();
        if (condition())
            return true;
        QThread::msleep(5);
    } while (elapsed.elapsed() < timeout);
    return false;
}

static QPushButton *button(SleepShare &window, const QString &name)
{
    for (auto *b : window.findChildren<QPushButton *>())
        if (b->text() == name)
            return b;
    return nullptr;
}

static bool statusContains(SleepShare &window, const QString &text)
{
    for (auto *label : window.findChildren<QLabel *>())
        if (label->text().contains(text))
            return true;
    return false;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    SleepModel source, destination;
    if (!source.addRecord({QDate(2026, 12, 8), QTime(23, 0), QTime(7, 0), QStringLiteral("Тест TCP")}))
        return 1;
    SleepShare sender(&source), receiver(&destination);
    sender.setAttribute(Qt::WA_DeleteOnClose, false);
    receiver.setAttribute(Qt::WA_DeleteOnClose, false);
    const auto sourceControls = sender.findChildren<QSpinBox *>();
    const auto destControls = receiver.findChildren<QSpinBox *>();
    auto *sourceProtocol = sender.findChild<QComboBox *>();
    auto *destProtocol = receiver.findChild<QComboBox *>();
    if (!sourceProtocol || !destProtocol || sourceControls.size() != 2 || destControls.size() != 2)
        return 2;
    sourceProtocol->setCurrentIndex(1);
    destProtocol->setCurrentIndex(1);

    QTcpServer reserve;
    reserve.setProxy(QNetworkProxy::NoProxy);
    if (!reserve.listen(QHostAddress::LocalHost))
        return 3;
    const auto port = reserve.serverPort();
    reserve.close();
    sourceControls.at(1)->setValue(port);
    destControls.at(0)->setValue(port);
    auto *listen = button(receiver, QStringLiteral("Открыть порт приёма"));
    auto *send = button(sender, QStringLiteral("Отправить журнал"));
    auto *apply = button(receiver, QStringLiteral("Добавить полученные записи"));
    if (!listen || !send || !apply)
        return 4;
    listen->click();
    send->click();
    if (!until([&] { return apply->isEnabled(); }) || destination.count() != 0)
        return 5;
    if (!until([&] { return statusContains(sender, QStringLiteral("TCP-передача завершена")); }))
        return 16;
    apply->click();
    if (destination.count() != 1 || destination.records().front().note != source.records().front().note)
        return 6;

    // Feed the header and payload in several separately processed pieces.
    QTcpSocket raw;
    raw.setProxy(QNetworkProxy::NoProxy);
    raw.connectToHost(QHostAddress::LocalHost, port);
    if (!until([&] { return raw.state() == QAbstractSocket::ConnectedState; }))
        return 7;
    const auto payload = "sleep-log/1\n" + SleepStorage::toJson(source.records());
    QByteArray frame(4, char(0));
    qToBigEndian<quint32>(quint32(payload.size()), frame.data());
    frame += payload;
    raw.write(frame.left(2));
    raw.flush();
    if (until([&] { return apply->isEnabled(); }, 120))
        return 8;
    raw.write(frame.mid(2, 6));
    raw.flush();
    if (until([&] { return apply->isEnabled(); }, 120))
        return 9;
    raw.write(frame.mid(8));
    raw.flush();
    if (!until([&] { return apply->isEnabled(); }) || destination.count() != 1)
        return 10;
    apply->click();
    if (destination.count() != 1 || !until([&] { return raw.state() == QAbstractSocket::UnconnectedState; }))
        return 11;

    // Oversized header rejected before JSON parsing.
    raw.connectToHost(QHostAddress::LocalHost, port);
    if (!until([&] { return raw.state() == QAbstractSocket::ConnectedState; }))
        return 12;
    QByteArray invalid(4, char(0));
    qToBigEndian<quint32>(512 * 1024 + 1, invalid.data());
    raw.write(invalid);
    raw.flush();
    if (!until([&] { return statusContains(receiver, QStringLiteral("Недопустимый размер")); })
        || apply->isEnabled()
        || !until([&] { return raw.state() == QAbstractSocket::UnconnectedState; }))
        return 13;
    raw.connectToHost(QHostAddress::LocalHost, port);
    if (!until([&] { return raw.state() == QAbstractSocket::ConnectedState; }))
        return 14;
    raw.write(frame.left(6));
    raw.flush();
    raw.disconnectFromHost();
    if (!until([&] { return statusContains(receiver, QStringLiteral("не полностью")); })
        || apply->isEnabled())
        return 15;
    raw.connectToHost(QHostAddress::LocalHost, port);
    if (!until([&] { return raw.state() == QAbstractSocket::ConnectedState; }))
        return 17;
    raw.write(frame.left(2));
    raw.flush();
    if (!until([&] { return statusContains(receiver, QStringLiteral("Истекло время")); }, 6500)
        || apply->isEnabled())
        return 18;
    qInfo() << "TCP passed: two dialogs, preview before save, fragmented frame, deduplication,"
            << "oversized rejection, truncated rejection and read timeout";
    return 0;
}
