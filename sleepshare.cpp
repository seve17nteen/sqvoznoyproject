#include "sleepshare.h"
#include "sleepstorage.h"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QUdpSocket>

namespace {
const QByteArray prefix = "sleep-log/1\n";
constexpr qsizetype maxDatagram = 60 * 1024;
QString key(const SleepRecord &record)
{
    return record.date.toString(Qt::ISODate) + u'|' + record.sleepTime.toString("HH:mm")
         + u'|' + record.wakeTime.toString("HH:mm") + u'|' + record.note;
}
}

SleepShare::SleepShare(SleepModel *model, QWidget *parent)
    : QDialog(parent), m_model(model), m_socket(new QUdpSocket(this)),
      m_address(new QLineEdit("127.0.0.1", this)), m_localPort(new QSpinBox(this)),
      m_remotePort(new QSpinBox(this)), m_status(new QLabel(this)),
      m_apply(new QPushButton(tr("Добавить полученные записи"), this))
{
    setWindowTitle(tr("Обмен журналом по UDP"));
    m_socket->setProxy(QNetworkProxy::NoProxy);
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QFormLayout(this);
    m_localPort->setRange(1024, 65535);
    m_remotePort->setRange(1024, 65535);
    m_localPort->setValue(45460);
    m_remotePort->setValue(45461);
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
    connect(listen, &QPushButton::clicked, this, &SleepShare::startListening);
    connect(sendButton, &QPushButton::clicked, this, &SleepShare::send);
    connect(m_socket, &QUdpSocket::readyRead, this, &SleepShare::receive);
    connect(m_apply, &QPushButton::clicked, this, &SleepShare::applyReceived);
}

void SleepShare::startListening()
{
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
    const auto packet = prefix + SleepStorage::toJson(m_model->records());
    if (packet.size() > maxDatagram) {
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
        const auto packet = m_socket->receiveDatagram(maxDatagram + 1);
        const auto data = packet.data();
        if (!packet.isValid() || data.size() > maxDatagram || !data.startsWith(prefix))
            continue;

        QString error;
        const auto received = SleepStorage::fromJson(data.mid(prefix.size()), error);
        if (!received) {
            m_status->setText(error);
            continue;
        }
        m_pending = *received;
        m_apply->setEnabled(!m_pending.isEmpty());
        m_status->setText(tr("Получено %1 записей с %2. Проверьте отправителя перед добавлением.")
                          .arg(m_pending.size()).arg(packet.senderAddress().toString()));
    }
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
