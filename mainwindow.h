#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPointer>
#include <QTableWidget>
#include <QTimer>
#include <QMetaObject>
#include <QList>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include "widgets.h"
#include "adaptivefield.h"   // ЛР4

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

private:
    void setupUi();
    static QString policyName(QSizePolicy::Policy p);

    QWidget *m_centralWidget;
    QVBoxLayout *m_rootLayout;                 // ЛР4: основной layout
    QTableWidget *m_table;

    AdaptiveLineEdit *m_dateEdit;              // ЛР4: тип изменён
    AdaptiveLineEdit *m_sleepTimeEdit;
    AdaptiveLineEdit *m_wakeTimeEdit;
    AdaptiveTextEdit *m_noteEdit;              // ЛР4: новое поле
    bool m_noteExpanding = true;

    QList<QWidget*> m_trackedFields;           // ЛР4: что дампить

    QPointer<LogButton> m_demoButton;

    // ЛР3
    QTimer *m_clockTimer;
    QWidget *m_dynamicButtonsContainer;
    QHBoxLayout *m_dynamicButtonsLayout;
    QList<QMetaObject::Connection> m_dynamicConnections;
};

#endif // MAINWINDOW_H