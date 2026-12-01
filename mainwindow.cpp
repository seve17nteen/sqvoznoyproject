#include "mainwindow.h"

#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>          // ЛР4
#include <QLabel>
#include <QMessageBox>
#include <QHeaderView>
#include <QTableWidgetItem>
#include <QAction>
#include <QDateTime>
#include <QRandomGenerator>
#include <QResizeEvent>         // ЛР4
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupUi();

    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, [this]() {
        updateClock();
    });
    m_clockTimer->start(1000);
}

MainWindow::~MainWindow()
{
    qDebug() << "[DESTROY] MainWindow";
    if (m_clockTimer->isActive()) {
        m_clockTimer->stop();
    }
}

void MainWindow::setupUi()
{
    setWindowTitle("Трекер сна - Сквозной проект");
    resize(800, 650);

    // --- 1. Меню и панель инструментов ---
    QMenu *fileMenu = menuBar()->addMenu("Файл");
    QAction *exitAction = fileMenu->addAction("Выход");
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    // ЛР4: меню «Вид» - отступы и зазоры
    QMenu *viewMenu = menuBar()->addMenu("Вид");
    connect(viewMenu->addAction("Компактный"), &QAction::triggered,
            this, &MainWindow::setCompactMode);
    connect(viewMenu->addAction("Развёрнутый"), &QAction::triggered,
            this, &MainWindow::setComfortableMode);

    // ЛР4: меню «Отладка» - политики и дампы
    QMenu *debugMenu = menuBar()->addMenu("Отладка");
    connect(debugMenu->addAction("Заметка: тянуть/фикс."), &QAction::triggered,
            this, &MainWindow::toggleNotePolicy);
    connect(debugMenu->addAction("Дамп политик"), &QAction::triggered,
            this, &MainWindow::dumpSizePolicies);
    connect(debugMenu->addAction("Дамп размеров"), &QAction::triggered,
            this, &MainWindow::dumpSizes);

    QMenu *helpMenu = menuBar()->addMenu("Справка");
    helpMenu->addAction("О программе");

    QToolBar *toolBar = addToolBar("Главная панель");
    QAction *addAction = toolBar->addAction("Добавить запись");
    connect(addAction, &QAction::triggered, this, &MainWindow::onAddSleepRecord);

    // --- 2. Центральный виджет ---
    m_centralWidget = new QWidget(this);
    setCentralWidget(m_centralWidget);

    m_rootLayout = new QVBoxLayout(m_centralWidget);   // ЛР4: член класса

    LogLabel *titleLabel = new LogLabel("Дневник сна", m_centralWidget);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    m_rootLayout->addWidget(titleLabel);

    // --- Форма ввода (ЛР4: QFormLayout вместо QHBoxLayout) ---
    auto *formLayout = new QFormLayout();
    formLayout->setContentsMargins(0, 0, 0, 0);   // отступы задаёт только m_rootLayout
    formLayout->setSpacing(8);

    m_dateEdit      = new AdaptiveLineEdit("Дата", m_centralWidget);
    m_sleepTimeEdit = new AdaptiveLineEdit("Засыпание", m_centralWidget);
    m_wakeTimeEdit  = new AdaptiveLineEdit("Пробуждение", m_centralWidget);

    m_dateEdit->setPlaceholderText("ДД.ММ.ГГГГ");
    m_sleepTimeEdit->setPlaceholderText("ЧЧ:ММ");
    m_wakeTimeEdit->setPlaceholderText("ЧЧ:ММ");

    // Короткие поля: Fixed по ширине + addStretch в строке
    auto addShortRow = [&](const QString &labelText, AdaptiveLineEdit *edit) {
        edit->setHorizontalPolicy(QSizePolicy::Fixed);
        edit->setVerticalPolicy(QSizePolicy::Fixed);
        edit->setMinimumWidth(120);
        auto *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(edit);
        row->addStretch();
        auto *lbl = new QLabel(labelText, m_centralWidget);
        lbl->setBuddy(edit);   // без setBuddy "&" виден в тексте метки
        formLayout->addRow(lbl, row);
    };
    addShortRow("&Дата:", m_dateEdit);
    addShortRow("&Засыпание:", m_sleepTimeEdit);
    addShortRow("&Пробуждение:", m_wakeTimeEdit);

    // Заметка - тянется в обе стороны
    m_noteEdit = new AdaptiveTextEdit("Заметка", m_centralWidget);
    m_noteEdit->setHorizontalPolicy(QSizePolicy::Expanding);
    m_noteEdit->setVerticalPolicy(QSizePolicy::Expanding);
    m_noteEdit->setPlaceholderText("Как спалось, что мешало...");
    m_noteEdit->setMinimumHeight(50);
    formLayout->addRow(QStringLiteral("&Заметка:"), m_noteEdit);

    m_rootLayout->addLayout(formLayout, 1);   // stretch 1 против 3 у таблицы

    // Кнопка «Добавить» прижата вправо (addStretch)
    auto *addRow = new QHBoxLayout();
    LogButton *btnAdd = new LogButton("Добавить", m_centralWidget);
    connect(btnAdd, &QPushButton::clicked, this, &MainWindow::onAddSleepRecord);
    addRow->addStretch();
    addRow->addWidget(btnAdd);
    m_rootLayout->addLayout(addRow);

    m_trackedFields = { m_dateEdit, m_sleepTimeEdit, m_wakeTimeEdit,
                       m_noteEdit, m_table = nullptr };   // таблица добавится ниже

    // --- Таблица ---
    m_table = new QTableWidget(m_centralWidget);
    m_table->setColumnCount(4);                              // ЛР4: + заметка
    m_table->setHorizontalHeaderLabels({"Дата", "Засыпание", "Пробуждение", "Заметка"});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_rootLayout->addWidget(m_table, 3);

    m_trackedFields.removeLast();
    m_trackedFields.append(m_table);

    // --- 3. Динамические кнопки (ЛР3) ---
    m_rootLayout->addWidget(new QLabel("Быстрые записи (динамические кнопки):", m_centralWidget));

    m_dynamicButtonsContainer = new QWidget(m_centralWidget);
    m_dynamicButtonsLayout = new QHBoxLayout(m_dynamicButtonsContainer);
    m_dynamicButtonsLayout->setContentsMargins(0, 0, 0, 0);
    m_dynamicButtonsLayout->addStretch();   // ЛР4: кнопки не растягиваются на всю ширину
    m_rootLayout->addWidget(m_dynamicButtonsContainer);

    QHBoxLayout *dynamicControls = new QHBoxLayout();
    LogButton *btnReminder = new LogButton("Напомнить о сне (singleShot)", m_centralWidget);
    connect(btnReminder, &QPushButton::clicked, this, &MainWindow::showSleepReminder);
    LogButton *btnAddQuick = new LogButton("+ Быстрая запись", m_centralWidget);
    connect(btnAddQuick, &QPushButton::clicked, this, &MainWindow::addQuickRecordButton);
    LogButton *btnClear = new LogButton("Очистить быстрые записи", m_centralWidget);
    connect(btnClear, &QPushButton::clicked, this, &MainWindow::clearDynamicButtons);

    dynamicControls->addWidget(btnReminder);
    dynamicControls->addWidget(btnAddQuick);
    dynamicControls->addWidget(btnClear);
    dynamicControls->addStretch();           // ЛР4
    m_rootLayout->addLayout(dynamicControls);

    // --- 4. Статус-бар и ЛР2 ---
    statusBar()->showMessage("Готово к работе");
    m_demoButton = new LogButton("Демо setParent(nullptr)", this);
    statusBar()->addPermanentWidget(m_demoButton.data());
    connect(m_demoButton.data(), &QPushButton::clicked, this, &MainWindow::demoDetaching);

    setComfortableMode();   // ЛР4: стартовые отступы
}

// ================= ЛР4 =================

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    qDebug() << "[RESIZE] окно ->" << event->size().width() << "x"
             << event->size().height()
             << "| таблица:" << m_table->width() << "x" << m_table->height();
}

void MainWindow::setCompactMode()
{
    m_rootLayout->setContentsMargins(8, 8, 8, 8);
    m_rootLayout->setSpacing(4);
    qDebug() << "[MARGIN] компактный: margins=8, spacing=4";
}

void MainWindow::setComfortableMode()
{
    m_rootLayout->setContentsMargins(24, 24, 24, 24);
    m_rootLayout->setSpacing(12);
    qDebug() << "[MARGIN] развёрнутый: margins=24, spacing=12";
}

void MainWindow::toggleNotePolicy()
{
    m_noteExpanding = !m_noteExpanding;
    m_noteEdit->setVerticalPolicy(
        m_noteExpanding ? QSizePolicy::Expanding : QSizePolicy::Fixed);
    qDebug() << "[TOGGLE] заметка вертикально ->"
             << (m_noteExpanding ? "Expanding" : "Fixed");
}

QString MainWindow::policyName(QSizePolicy::Policy p)
{
    switch (p) {
    case QSizePolicy::Fixed:            return "Fixed";
    case QSizePolicy::Minimum:          return "Minimum";
    case QSizePolicy::Maximum:          return "Maximum";
    case QSizePolicy::Preferred:        return "Preferred";
    case QSizePolicy::Expanding:        return "Expanding";
    case QSizePolicy::MinimumExpanding: return "MinimumExpanding";
    case QSizePolicy::Ignored:          return "Ignored";
    default:                            return "Other";
    }
}

void MainWindow::dumpSizePolicies()
{
    qDebug() << "===== ДАМП ПОЛИТИК =====";
    for (QWidget *w : m_trackedFields) {
        const QSizePolicy sp = w->sizePolicy();
        qDebug().noquote() << "  " << w->metaObject()->className()
                           << " horiz=" << policyName(sp.horizontalPolicy())
                           << " vert="  << policyName(sp.verticalPolicy());
    }
    qDebug() << "========================";
}

void MainWindow::dumpSizes()
{
    qDebug() << "===== ДАМП РАЗМЕРОВ (текущий | sizeHint | minHint) =====";
    for (QWidget *w : m_trackedFields) {
        qDebug().noquote() << "  " << w->metaObject()->className()
        << " cur=" << w->width() << "x" << w->height()
        << " hint=" << w->sizeHint().width() << "x" << w->sizeHint().height()
        << " min=" << w->minimumSizeHint().width() << "x"
        << w->minimumSizeHint().height();
    }
    qDebug() << "=========================================================";
}

// ================= ЛР3 =================

void MainWindow::updateClock()
{
    QString timeStr = QDateTime::currentDateTime().toString("hh:mm:ss");
    statusBar()->showMessage("Текущее время: " + timeStr);
}

void MainWindow::showSleepReminder()
{
    statusBar()->showMessage("Таймер напоминания установлен на 5 секунд...", 5000);
    qDebug() << "[TIMER] Установлен singleShot на 5000 мс";

    QTimer::singleShot(5000, this, [this]() {
        QMessageBox::information(this, "Напоминание",
                                 "Пора спать! Не забудьте внести запись в дневник.");
        qDebug() << "[TIMER] singleShot сработал - показано напоминание";
    });
}

void MainWindow::addQuickRecordButton()
{
    int hours = QRandomGenerator::global()->bounded(4, 12);
    LogButton *btn = new LogButton(QString("Спал %1 ч.").arg(hours), m_dynamicButtonsContainer);

    // ЛР4: вставляем ПЕРЕД пружиной (она всегда последний элемент)
    m_dynamicButtonsLayout->insertWidget(m_dynamicButtonsLayout->count() - 1, btn);

    QMetaObject::Connection conn = connect(btn, &QPushButton::clicked, this, [this, hours]() {
        QString date = QDateTime::currentDateTime().toString("dd.MM.yyyy");
        int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(date));
        m_table->setItem(row, 1, new QTableWidgetItem(QString("%1:00").arg(24 - hours)));
        m_table->setItem(row, 2, new QTableWidgetItem("07:00"));
        statusBar()->showMessage(QString("Добавлена быстрая запись: %1 часов").arg(hours), 3000);
    });
    m_dynamicConnections.append(conn);

    qDebug() << "[DYNAMIC] Создано соединение для кнопки. Всего соединений:"
             << m_dynamicConnections.size();
}

void MainWindow::clearDynamicButtons()
{
    for (QMetaObject::Connection &c : m_dynamicConnections) {
        if (c) disconnect(c);
    }
    m_dynamicConnections.clear();

    // ЛР4: count() > 1, чтобы не удалить пружину (последний элемент)
    while (m_dynamicButtonsLayout->count() > 1) {
        QLayoutItem *item = m_dynamicButtonsLayout->takeAt(0);
        if (QWidget *widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    statusBar()->showMessage("Динамические соединения разорваны, кнопки удалены.", 3000);
    qDebug() << "[DYNAMIC] Все динамические кнопки удалены.";
}

// ================= ЛР1 и ЛР2 =================

void MainWindow::onAddSleepRecord()
{
    QString date = m_dateEdit->text().trimmed();
    QString sleepTime = m_sleepTimeEdit->text().trimmed();
    QString wakeTime = m_wakeTimeEdit->text().trimmed();
    QString note = m_noteEdit->toPlainText().trimmed();   // ЛР4

    if (date.isEmpty() || sleepTime.isEmpty() || wakeTime.isEmpty()) {
        QMessageBox::warning(this, "Ошибка", "Заполните дату, время засыпания и пробуждения!");
        return;
    }

    int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(date));
    m_table->setItem(row, 1, new QTableWidgetItem(sleepTime));
    m_table->setItem(row, 2, new QTableWidgetItem(wakeTime));
    m_table->setItem(row, 3, new QTableWidgetItem(note));

    m_dateEdit->clear();
    m_sleepTimeEdit->clear();
    m_wakeTimeEdit->clear();
    m_noteEdit->clear();

    statusBar()->showMessage("Запись успешно добавлена", 3000);
}

void MainWindow::demoDetaching()
{
    qDebug() << "[DEMO] Начинаем тест setParent(nullptr)";

    QWidget *tempOwner = new QWidget(this);
    tempOwner->setObjectName("TempOwner");

    LogLabel *child1 = new LogLabel("Ребенок TempOwner 1", tempOwner);
    Q_UNUSED(child1);
    LogLabel *child2 = new LogLabel("Отвязанный ребенок", tempOwner);

    qDebug() << "[DEMO] Количество детей tempOwner до detach:" << tempOwner->children().size();
    child2->setParent(nullptr);
    qDebug() << "[DEMO] Количество детей tempOwner после detach:" << tempOwner->children().size();

    delete tempOwner;
    qDebug() << "[DEMO] Удаляем отвязанный child2 вручную";
    delete child2;

    statusBar()->showMessage("Демо setParent(nullptr) выполнено! Смотри Application Output.", 5000);
}