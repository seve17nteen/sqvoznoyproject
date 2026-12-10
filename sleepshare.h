#pragma once

#include "sleepmodel.h"
#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QUdpSocket;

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

    SleepModel *m_model;
    QUdpSocket *m_socket;
    QLineEdit *m_address;
    QSpinBox *m_localPort;
    QSpinBox *m_remotePort;
    QLabel *m_status;
    QPushButton *m_apply;
    QList<SleepRecord> m_pending;
};
