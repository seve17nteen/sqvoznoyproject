#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QMetaObject>
#include <QList>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "widgets.h"
#include "adaptivefield.h"

class QTableView;
class QSortFilterProxyModel;
class QLabel;
class QSequentialAnimationGroup;
class QThread;
class PlatformServices;
class SleepModel;
class SleepChartWidget;

// Main window: routes user events to the model, storage, and platform services.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void resizeEvent(QResizeEvent *event) override;   // ЛР4

private slots:
    void onAddSleepRecord();
    void demoDetaching();

    // ЛР3
    void updateClock();
    void showSleepReminder();
    void addQuickRecordButton();
    void clearDynamicButtons();

    // ЛР4
    void setCompactMode();
    void setComfortableMode();
    void toggleNotePolicy();
    void dumpSizePolicies();
    void dumpSizes();

    // ЛР5
    void removeSelected();
    void clearAll();
    void refreshStats();
    void exportSummary();
    void findRecord();
    void showRecordNotification();
    void importFromTsv();
    void saveJournal();
    void loadJournal();
    void showWeather();

private:
    enum class JournalFormat { Json, Csv, Xml };

    void setupUi();
    void exportJournal(JournalFormat format);
    void importJournal(JournalFormat format);
    static QString journalFilter(JournalFormat format);
    static QString journalSuffix(JournalFormat format);
    static QString policyName(QSizePolicy::Policy p);

    QWidget *m_centralWidget;
    QVBoxLayout *m_rootLayout;

    // ЛР5: модель и представление
    SleepModel *m_model;
    QTableView *m_table;
    QSortFilterProxyModel *m_tableModel;
    QLabel *m_statsLabel;
    SleepChartWidget *m_chart;   // ЛР6
    QLabel *m_recordNotification;
    QSequentialAnimationGroup *m_notificationAnimation;
    QThread *m_importThread = nullptr;
    PlatformServices *m_platform;

    AdaptiveLineEdit *m_dateEdit;
    AdaptiveLineEdit *m_sleepTimeEdit;
    AdaptiveLineEdit *m_wakeTimeEdit;
    AdaptiveTextEdit *m_noteEdit;
    bool m_noteExpanding = true;

    QList<QWidget*> m_trackedFields;

    QPointer<LogButton> m_demoButton;

    // ЛР3
    QTimer *m_clockTimer;
    QWidget *m_dynamicButtonsContainer;
    QHBoxLayout *m_dynamicButtonsLayout;
    QList<QMetaObject::Connection> m_dynamicConnections;
};

#endif // MAINWINDOW_H
