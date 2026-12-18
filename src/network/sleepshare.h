#pragma once

#include "sleepmodel.h"
#include <QByteArray>
#include <QDialog>

class QComboBox;
class QHostAddress;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTcpServer;
class QTcpSocket;
class QUdpSocket;

// Explicit preview and confirmation for transfers over UDP or framed TCP.
class SleepShare : public QDialog
{
    Q_OBJECT

public:
    explicit SleepShare(SleepModel *model, QWidget *parent = nullptr);

private:
    void startListening();
    void send();
    void receive();
    void applyReceived();
    bool usesTcp() const;
    void changeTransport();
    void acceptTcp();
    void readTcp();
    void finishTcpRead(const QString &error = {});
    void sendTcp(const QByteArray &packet, const QHostAddress &host);
    bool stagePacket(const QByteArray &data, const QHostAddress &sender);

    SleepModel *m_model;
    QUdpSocket *m_socket;
    QTcpServer *m_tcpServer;
    QTcpSocket *m_tcpIncoming = nullptr;
    QTcpSocket *m_tcpOutgoing = nullptr;
    QComboBox *m_protocol;
    QByteArray m_tcpBuffer;
    quint32 m_tcpExpected = 0;
    QLineEdit *m_address;
    QSpinBox *m_localPort;
    QSpinBox *m_remotePort;
    QLabel *m_status;
    QPushButton *m_apply;
    QList<SleepRecord> m_pending;
};
