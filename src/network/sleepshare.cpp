#include "sleepshare.h"
#include "sleepstorage.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QtEndian>

#include <utility>

namespace {
const QByteArray PROTOCOL_PREFIX = "sleep-log/1\n";
constexpr qsizetype MAX_DATAGRAM = 60 * 1024;
constexpr quint32 MAX_TCP_PACKET = 512 * 1024;
constexpr qsizetype FRAME_HEADER_SIZE = sizeof(quint32);
constexpr int TCP_TIMEOUT_MS = 5000;
constexpr int MIN_PORT = 1024;
constexpr int MAX_PORT = 65535;
constexpr int DEFAULT_LISTEN_PORT = 45460;
constexpr int DEFAULT_DESTINATION_PORT = 45461;
QString key(const SleepRecord &record)
{
    return record.date.toString(Qt::ISODate) + u'|' + record.sleepTime.toString("HH:mm")
         + u'|' + record.wakeTime.toString("HH:mm") + u'|' + record.note;
}
}

SleepShare::SleepShare(SleepModel *model, QWidget *parent)
    : QDialog(parent), m_model(model), m_socket(new QUdpSocket(this)),
      m_tcpServer(new QTcpServer(this)), m_protocol(new QComboBox(this)),
      m_address(new QLineEdit("127.0.0.1", this)), m_localPort(new QSpinBox(this)),
      m_remotePort(new QSpinBox(this)), m_status(new QLabel(this)),
      m_apply(new QPushButton(tr("Добавить полученные записи"), this))
{
    setWindowTitle(tr("Обмен журналом: UDP / TCP"));
    m_socket->setProxy(QNetworkProxy::NoProxy);
    m_tcpServer->setProxy(QNetworkProxy::NoProxy);
    m_tcpServer->setMaxPendingConnections(1);
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QFormLayout(this);
    m_localPort->setRange(MIN_PORT, MAX_PORT);
    m_remotePort->setRange(MIN_PORT, MAX_PORT);
    m_localPort->setValue(DEFAULT_LISTEN_PORT);
    m_remotePort->setValue(DEFAULT_DESTINATION_PORT);
    m_protocol->addItems({QStringLiteral("UDP"), QStringLiteral("TCP")});
    layout->addRow(tr("Протокол"), m_protocol);
    layout->addRow(tr("Порт приёма"), m_localPort);
    layout->addRow(tr("IPv4 получателя"), m_address);
    layout->addRow(tr("Порт получателя"), m_remotePort);

    auto *listen = new QPushButton(tr("Открыть порт приёма"), this);
    auto *sendButton = new QPushButton(tr("Отправить журнал"), this);
    layout->addRow(listen, sendButton);
    m_apply->setEnabled(false);
    layout->addRow(m_apply);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    layout->addRow(m_status);
    connect(m_protocol, &QComboBox::currentIndexChanged, this, &SleepShare::changeTransport);
    connect(m_tcpServer, &QTcpServer::newConnection, this, &SleepShare::acceptTcp);
    connect(listen, &QPushButton::clicked, this, &SleepShare::startListening);
    connect(sendButton, &QPushButton::clicked, this, &SleepShare::send);
    connect(m_socket, &QUdpSocket::readyRead, this, &SleepShare::receive);
    connect(m_apply, &QPushButton::clicked, this, &SleepShare::applyReceived);
}

void SleepShare::startListening()
{
    if (usesTcp()) {
        m_tcpServer->close();
        finishTcpRead();
        if (!m_tcpServer->listen(QHostAddress::LocalHost, quint16(m_localPort->value()))) {
            m_status->setText(m_tcpServer->errorString());
            return;
        }
        m_status->setText(tr("Слушаю TCP: 127.0.0.1:%1.").arg(m_tcpServer->serverPort()));
        return;
    }
    m_socket->close();
    if (!m_socket->bind(QHostAddress::AnyIPv4, quint16(m_localPort->value()), QUdpSocket::DontShareAddress)) {
        m_status->setText(m_socket->errorString());
        return;
    }
    m_status->setText(tr("Слушаю порт %1.").arg(m_socket->localPort()));
}

void SleepShare::send()
{
    const QHostAddress host(m_address->text().trimmed());
    if (host.protocol() != QAbstractSocket::IPv4Protocol || host.isMulticast()
        || host == QHostAddress::AnyIPv4 || host == QHostAddress::Broadcast) {
        m_status->setText(tr("Введите адрес получателя IPv4."));
        return;
    }
    const auto packet = PROTOCOL_PREFIX + SleepStorage::toJson(m_model->records());
    if (usesTcp()) {
        if (packet.size() > MAX_TCP_PACKET) {
            m_status->setText(tr("Журнал больше 512 КиБ. Передайте его как файл JSON."));
            return;
        }
        sendTcp(packet, host);
        return;
    }
    if (packet.size() > MAX_DATAGRAM) {
        m_status->setText(tr("Журнал больше 60 КиБ. Передайте его как файл JSON."));
        return;
    }
    // A sender need not open the configured receive port. Bind an ephemeral
    // IPv4 endpoint on first send; keep an already-open receive port unchanged.
    if (m_socket->state() == QAbstractSocket::UnconnectedState
        && !m_socket->bind(QHostAddress::AnyIPv4, quint16(0))) {
        m_status->setText(m_socket->errorString());
        return;
    }
    if (m_socket->writeDatagram(packet, host, quint16(m_remotePort->value())) != packet.size()) {
        m_status->setText(m_socket->errorString());
        return;
    }
    m_status->setText(tr("Пакет отправлен. Подтверждение доставки UDP не гарантирует."));
}

void SleepShare::receive()
{
    while (m_socket->hasPendingDatagrams()) {
        const auto packet = m_socket->receiveDatagram(MAX_DATAGRAM + 1);
        if (packet.isValid() && packet.data().size() <= MAX_DATAGRAM)
            stagePacket(packet.data(), packet.senderAddress());
    }
}

bool SleepShare::usesTcp() const
{
    return m_protocol->currentIndex() == 1;
}

// Do not leave an old listener active after selecting another transport.
void SleepShare::changeTransport()
{
    m_socket->close();
    m_tcpServer->close();
    finishTcpRead();
    if (auto *socket = std::exchange(m_tcpOutgoing, nullptr)) {
        socket->abort();
        socket->deleteLater();
    }
    m_pending.clear();
    m_apply->setEnabled(false);
    m_status->setText(usesTcp()
        ? tr("TCP: приём только на этом компьютере (127.0.0.1). Откройте порт приёма.")
        : tr("UDP: откройте порт приёма перед обменом."));
}

void SleepShare::acceptTcp()
{
    while (auto *socket = m_tcpServer->nextPendingConnection()) {
        socket->setParent(this);
        if (m_tcpIncoming) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        m_tcpIncoming = socket;
        socket->setReadBufferSize(FRAME_HEADER_SIZE + MAX_TCP_PACKET + 1);
        connect(socket, &QTcpSocket::readyRead, this, &SleepShare::readTcp);
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            if (socket != m_tcpIncoming)
                return;
            readTcp();
            if (socket == m_tcpIncoming)
                finishTcpRead(tr("TCP-соединение закрыто: журнал получен не полностью."));
        });
        QTimer::singleShot(TCP_TIMEOUT_MS, socket, [this, socket] {
            if (socket == m_tcpIncoming)
                finishTcpRead(tr("Истекло время ожидания TCP-журнала."));
        });
        // Qt can accept a socket after its first bytes are already buffered.
        readTcp();
    }
}

// One big-endian size followed by exactly one versioned JSON packet.
void SleepShare::readTcp()
{
    if (!m_tcpIncoming)
        return;

    const qsizetype limit = FRAME_HEADER_SIZE + MAX_TCP_PACKET + 1;
    m_tcpBuffer += m_tcpIncoming->read(limit - m_tcpBuffer.size());
    if (m_tcpExpected == 0 && m_tcpBuffer.size() >= FRAME_HEADER_SIZE) {
        m_tcpExpected = qFromBigEndian<quint32>(m_tcpBuffer.constData());
        if (m_tcpExpected < PROTOCOL_PREFIX.size() || m_tcpExpected > MAX_TCP_PACKET) {
            finishTcpRead(tr("Недопустимый размер TCP-журнала."));
            return;
        }
    }
    if (m_tcpExpected == 0)
        return;

    const qsizetype frameSize = FRAME_HEADER_SIZE + m_tcpExpected;
    if (m_tcpBuffer.size() < frameSize)
        return;
    if (m_tcpBuffer.size() > frameSize) {
        finishTcpRead(tr("Лишние данные после TCP-журнала."));
        return;
    }
    if (!stagePacket(m_tcpBuffer.mid(FRAME_HEADER_SIZE), m_tcpIncoming->peerAddress()))
        m_status->setText(tr("Неверный формат TCP-журнала."));
    finishTcpRead();
}

void SleepShare::finishTcpRead(const QString &error)
{
    m_tcpBuffer.clear();
    m_tcpExpected = 0;
    if (auto *socket = std::exchange(m_tcpIncoming, nullptr)) {
        socket->abort();
        socket->deleteLater();
    }
    if (!error.isEmpty())
        m_status->setText(error);
}

void SleepShare::sendTcp(const QByteArray &packet, const QHostAddress &host)
{
    if (!host.isLoopback()) {
        m_status->setText(tr("Для TCP используйте локальный адрес 127.0.0.1."));
        return;
    }
    if (m_tcpOutgoing) {
        m_status->setText(tr("Дождитесь окончания текущей отправки."));
        return;
    }

    auto *socket = new QTcpSocket(this);
    m_tcpOutgoing = socket;
    socket->setProxy(QNetworkProxy::NoProxy);
    QByteArray frame(FRAME_HEADER_SIZE, char(0));
    qToBigEndian<quint32>(quint32(packet.size()), frame.data());
    frame += packet;
    const auto done = [this, socket](const QString &message) {
        if (socket != m_tcpOutgoing)
            return;
        m_tcpOutgoing = nullptr;
        socket->abort();
        socket->deleteLater();
        m_status->setText(message);
    };
    connect(socket, &QTcpSocket::connected, this, [socket, frame, done] {
        if (socket->write(frame) != frame.size()) {
            done(tr("Не удалось отправить TCP-журнал."));
            return;
        }
        socket->disconnectFromHost(); // finishes buffered writes before closing
    });
    connect(socket, &QTcpSocket::disconnected, this, [socket, done] {
        done(socket->bytesToWrite() == 0
            ? tr("TCP-передача завершена. Запись журнала у получателя не подтверждена.")
            : tr("TCP-соединение прервано до отправки журнала."));
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [socket, done](QAbstractSocket::SocketError) {
        done(socket->errorString());
    });
    QTimer::singleShot(TCP_TIMEOUT_MS, socket, [done] {
        done(tr("Истекло время отправки TCP-журнала."));
    });
    m_status->setText(tr("Подключаюсь по TCP…"));
    socket->connectToHost(host, quint16(m_remotePort->value()));
}

// Both transports share parsing and preview; neither automatically saves.
bool SleepShare::stagePacket(const QByteArray &data, const QHostAddress &sender)
{
    if (!data.startsWith(PROTOCOL_PREFIX))
        return false;
    QString error;
    const auto received = SleepStorage::fromJson(data.mid(PROTOCOL_PREFIX.size()), error);
    if (!received) {
        m_status->setText(error);
        return false;
    }
    m_pending = *received;
    m_apply->setEnabled(!m_pending.isEmpty());
    m_status->setText(tr("Получено %1 записей с %2. Проверьте отправителя перед добавлением.")
                          .arg(m_pending.size()).arg(sender.toString()));
    return true;
}

void SleepShare::applyReceived()
{
    QSet<QString> existing;
    for (const auto &record : m_model->records())
        existing.insert(key(record));
    QList<SleepRecord> newRecords;
    for (const auto &record : std::as_const(m_pending)) {
        const auto id = key(record);
        if (!existing.contains(id)) {
            newRecords.append(record);
            existing.insert(id);
        }
    }
    if (!m_model->addRecords(newRecords))
        return;
    m_status->setText(tr("Добавлено %1 записей.").arg(newRecords.size()));
    m_pending.clear();
    m_apply->setEnabled(false);
}
