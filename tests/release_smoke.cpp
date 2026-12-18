#include "mainwindow.h"
#include "release_smoke.h"
#include "sleepmodel.h"
#include "sleepxml.h"
#include "sleepcsv.h"
#include "sleepstorage.h"
#include "sleepimport.h"
#include "sleepshare.h"

#include <QApplication>
#include <QStandardPaths>
#include <QDir>
#include <QComboBox>
#include <QMessageBox>
#include <QTableView>
#include <QTcpServer>
#include "sleepchart.h"
#include <QEventLoop>
#include <QFile>
#include <QLabel>
#include <QNetworkProxy>
#include <QPushButton>
#include <QSpinBox>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUdpSocket>
#include <QPixmap>
#include <QRegularExpression>
#include <QSettings>
#include <QUuid>

static bool testImportWorker(const QString &path)
{
    QFile file(path);
    const QByteArray sample = "2026-12-08\t23:00\t07:00\tTSV smoke\n";
    if (!file.open(QIODevice::WriteOnly) || file.write(sample) != sample.size())
        return false;
    file.close();

    QThread thread;
    auto *worker = new SleepImport;
    worker->moveToThread(&thread);
    QEventLoop loop;
    bool passed = false;
    QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    QObject::connect(&thread, &QThread::started, worker, [worker, path] { worker->readFile(path); });
    QObject::connect(worker, &SleepImport::completed, &loop,
        [&](const QList<SleepRecord> &records, const QString &error) {
            passed = error.isEmpty() && records.size() == 1
                     && SleepModel::durationMinutes(records.at(0)) == 480;
            loop.quit();
        }, Qt::QueuedConnection);
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    thread.start();
    loop.exec();
    thread.requestInterruption();
    thread.quit();
    thread.wait();
    return passed;
}

static bool testShare(SleepModel *source, bool viaTcp)
{
    SleepModel received;
    SleepShare sender(source), receiver(&received);
    // WA_DeleteOnClose is for heap-allocated production dialogs.
    sender.setAttribute(Qt::WA_DeleteOnClose, false);
    receiver.setAttribute(Qt::WA_DeleteOnClose, false);
    const auto button = [](SleepShare &dialog, const QString &text) -> QPushButton * {
        for (auto *item : dialog.findChildren<QPushButton *>())
            if (item->text() == text)
                return item;
        return nullptr;
    };
    QUdpSocket probe;
    probe.setProxy(QNetworkProxy::NoProxy);
    QTcpServer tcpProbe;
    tcpProbe.setProxy(QNetworkProxy::NoProxy);
    if (viaTcp) {
        auto *senderProtocol = sender.findChild<QComboBox *>();
        auto *receiverProtocol = receiver.findChild<QComboBox *>();
        if (!senderProtocol || !receiverProtocol)
            return false;
        senderProtocol->setCurrentIndex(1);
        receiverProtocol->setCurrentIndex(1);
    }
    const auto portsIn = receiver.findChildren<QSpinBox *>();
    const auto portsOut = sender.findChildren<QSpinBox *>();
    auto *listen = button(receiver, QStringLiteral("Открыть порт приёма"));
    auto *send = button(sender, QStringLiteral("Отправить журнал"));
    auto *apply = button(receiver, QStringLiteral("Добавить полученные записи"));
    if (portsIn.size() != 2 || portsOut.size() != 2 || !listen || !send || !apply
        || !(viaTcp ? tcpProbe.listen(QHostAddress::LocalHost, 0) : probe.bind(QHostAddress::LocalHost, quint16(0))))
        return false;
    const auto port = viaTcp ? tcpProbe.serverPort() : probe.localPort();
    probe.close();
    tcpProbe.close();
    portsIn.at(0)->setValue(port);
    portsOut.at(1)->setValue(port);
    listen->click();
    send->click();

    QEventLoop loop;
    QTimer cycle;
    cycle.setInterval(10);
    QObject::connect(&cycle, &QTimer::timeout, &loop, [&] {
        if (apply->isEnabled())
            loop.quit();
    });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    cycle.start();
    loop.exec();
    if (!apply->isEnabled() || received.count() != 0) {
        for (const auto *dialog : {&sender, &receiver})
            for (const auto *label : dialog->findChildren<QLabel *>())
                qWarning().noquote() << label->text();
        return false;
    }
    apply->click();
    return received.count() == source->count()
        && received.averageMinutes() == source->averageMinutes();
}

// Respond from the nested event loop that runs a modal QMessageBox.
static void answerMessage(MainWindow &window, QMessageBox::StandardButton answer)
{
    QTimer::singleShot(0, &window, [&window, answer] {
        for (auto *dialog : window.findChildren<QMessageBox *>()) {
            if (dialog->isVisible()) {
                if (auto *button = dialog->button(answer))
                    button->click();
            }
        }
    });
}

static bool testTableActions(MainWindow &window, SleepModel &model)
{
    auto *table = window.findChild<QTableView *>("sleepTable");
    auto *filter = window.findChild<QComboBox *>("durationFilter");
    auto *chart = window.findChild<SleepChartWidget *>("sleepChart");
    QPushButton *remove = nullptr;
    QPushButton *add = nullptr;
    for (auto *button : window.findChildren<QPushButton *>()) {
        if (button->text() == QStringLiteral("Удалить выбранную"))
            remove = button;
        if (button->text() == QStringLiteral("Добавить"))
            add = button;
    }
    if (!table || !filter || !chart || !remove || !add)
        return false;

    // Incomplete form and repeated clicks with no selection must not mutate the journal.
    constexpr int EMPTY_SELECTION_REPEATS = 12;
    table->clearSelection();
    for (int i = 0; i < EMPTY_SELECTION_REPEATS; ++i)
        remove->click();
    answerMessage(window, QMessageBox::Ok);
    add->click();
    if (model.count() != 2)
        return false;

    table->sortByColumn(SleepModel::DurationCol, Qt::AscendingOrder);
    auto *view = table->model();
    if (view->rowCount() != 2 || view->index(0, SleepModel::DurationCol).data(SleepModel::DurationRole).toInt() != 360)
        return false;
    filter->setCurrentIndex(1);
    if (view->rowCount() != 1 || view->index(0, SleepModel::DurationCol).data(SleepModel::DurationRole).toInt() != 360)
        return false;
    filter->setCurrentIndex(2);
    if (view->rowCount() != 1 || view->index(0, SleepModel::DurationCol).data(SleepModel::DurationRole).toInt() != 480)
        return false;
    filter->setCurrentIndex(3);
    if (view->rowCount() != 0)
        return false;
    filter->setCurrentIndex(0);
    if (!view->setData(view->index(1, SleepModel::WakeCol), QTime(8, 0), Qt::EditRole)
        || model.averageMinutes() != 450)
        return false;

    // Use the chart's actual selection signal after filtering and sorting.
    chart->barClicked(0);
    if (!table->selectionModel()->isRowSelected(0, QModelIndex()))
        return false;
    answerMessage(window, QMessageBox::No);
    remove->click();
    if (model.count() != 2)
        return false;
    answerMessage(window, QMessageBox::Yes);
    remove->click();
    return model.count() == 1 && model.averageMinutes() == 540;
}

// Release smoke test uses a unique test profile, never a real journal.
int runReleaseSmoke(const QString &screenshot)
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(QStringLiteral("SleepTrackerSmoke-") + QUuid::createUuid().toString(QUuid::Id128));
    const auto dataRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dataRoot.isEmpty())
        return 1;
    int result = 0;
    {
        MainWindow window;
        auto *model = window.findChild<SleepModel *>();
        if (!model || !model->addRecord({QDate(2026, 12, 8), QTime(23, 0), QTime(7, 0), QStringLiteral("Демо: через полночь")})
            || !model->addRecord({QDate(2026, 12, 9), QTime(0, 30), QTime(6, 30), QStringLiteral("Демо: утро")})
            || model->count() != 2 || model->averageMinutes() != 420) {
            result = 2;
        } else {
            window.show();
            QApplication::processEvents();
            if (!window.grab().save(screenshot))
                result = 3;
            QString error;
            const auto xmlPath = QDir(dataRoot).filePath(QStringLiteral("smoke.xml"));
            const bool saved = SleepXml::save(xmlPath, model->records(), error);
            const auto reloaded = saved ? SleepXml::load(xmlPath, error) : std::nullopt;
            if (!result && (!reloaded || reloaded->size() != 2
                || reloaded->at(0).note != model->records().at(0).note
                || SleepModel::durationMinutes(reloaded->at(0)) != 480))
                result = 5;
            const auto jsonPath = QDir(dataRoot).filePath(QStringLiteral("smoke.json"));
            const auto csvPath = QDir(dataRoot).filePath(QStringLiteral("smoke.csv"));
            const auto json = SleepStorage::save(jsonPath, model->records(), error)
                ? SleepStorage::load(jsonPath, error) : std::nullopt;
            const auto csv = SleepCsv::save(csvPath, model->records(), error)
                ? SleepCsv::load(csvPath, error) : std::nullopt;
            if (!result && (!json || !csv || json->size() != 2 || csv->size() != 2
                || json->at(0).note != csv->at(0).note))
                result = 8;
            if (!result && !testImportWorker(QDir(dataRoot).filePath(QStringLiteral("smoke.tsv"))))
                result = 10;
            if (!result && !testShare(model, false))
                result = 11;
            if (!result && !testShare(model, true))
                result = 12;
            if (!result && !testTableActions(window, *model))
                result = 9;
        }
    }
    if (!result) {
        if (QSettings().value(QStringLiteral("window/geometry")).toByteArray().isEmpty())
            result = 6;
        MainWindow reopened;
        const auto *model = reopened.findChild<SleepModel *>();
        if (!result && (!model || model->count() != 1 || model->averageMinutes() != 540))
            result = 4;
    }
    QSettings settings;
    settings.clear();
    settings.sync();
    QThreadPool::globalInstance()->waitForDone();
    QDir(dataRoot).removeRecursively();
    return result;
}

