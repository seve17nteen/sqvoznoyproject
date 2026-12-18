#include "mainwindow.h"
#include "sleepmodel.h"
#include "sleepdelegate.h"
#include "sleepchart.h"
#include "digitfilter.h"
#include "sleepimport.h"
#include "sleepstorage.h"
#include "sleepshare.h"
#include "sleepcsv.h"
#include "sleepxml.h"
#include "weatherclient.h"
#include "logger.h"
#include "platformservices.h"

#include <QApplication>
#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QHeaderView>
#include <QTableView>
#include <QComboBox>
#include "sleeptableproxy.h"
#include <QPersistentModelIndex>
#include <QAction>
#include <QDateTime>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QDebug>
#include <QFileDialog>
#include <QInputDialog>
#include <QIcon>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QProgressDialog>
#include <QThread>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QStringList>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_platform(new PlatformServices(this))
{
    setupUi();
    const QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    const auto displayMode = settings.value(QStringLiteral("window/displayMode")).toString();
    if (displayMode == QStringLiteral("compact"))
        setCompactMode();
    else if (displayMode == QStringLiteral("comfortable"))
        setComfortableMode();
    setWindowIcon(QIcon(":/icons/app.svg"));
    connect(m_platform, &PlatformServices::showRequested, this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    connect(m_platform, &PlatformServices::quitRequested, this, &QWidget::close);
    connect(m_platform, &PlatformServices::logLine, this, [](const QString &line) {
        qInfo().noquote() << line;
    });
    m_platform->initTray();

    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, [this]() {
        updateClock();
    });
    m_clockTimer->start(1000);
}

MainWindow::~MainWindow()
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    if (m_importThread) {
        m_importThread->requestInterruption();
        m_importThread->quit();
        m_importThread->wait();
    }
    qDebug() << "[DESTROY] MainWindow";
    if (m_clockTimer->isActive()) {
        m_clockTimer->stop();
    }
}

// Build the widgets and connect them to the shared model and its view adapter.
void MainWindow::setupUi()
{
    setWindowTitle("Трекер сна - Сквозной проект");
    resize(900, 820);

    // --- 1. Меню и панель инструментов ---
    QMenu *fileMenu = menuBar()->addMenu("Файл");
    QMenu *exchange = fileMenu->addMenu("Импорт и экспорт");
    connect(exchange->addAction("Экспорт журнала в JSON…"), &QAction::triggered,
            this, [this] { exportJournal(JournalFormat::Json); });
    connect(exchange->addAction("Экспорт журнала в CSV…"), &QAction::triggered,
            this, [this] { exportJournal(JournalFormat::Csv); });
    connect(exchange->addAction("Экспорт журнала в XML…"), &QAction::triggered,
            this, [this] { exportJournal(JournalFormat::Xml); });
    connect(exchange->addAction("Импорт записей из JSON…"), &QAction::triggered,
            this, [this] { importJournal(JournalFormat::Json); });
    connect(exchange->addAction("Импорт записей из CSV…"), &QAction::triggered,
            this, [this] { importJournal(JournalFormat::Csv); });
    connect(exchange->addAction("Импорт записей из XML…"), &QAction::triggered,
            this, [this] { importJournal(JournalFormat::Xml); });
    connect(fileMenu->addAction("Обмен журналом по UDP/TCP…"), &QAction::triggered, this, [this] {
        if (auto *existing = findChild<SleepShare *>()) {
            existing->show();
            existing->activateWindow();
            return;
        }
        auto *dialog = new SleepShare(m_model, this);
        dialog->show();
    });
    connect(fileMenu->addAction("Сохранить журнал в JSON"), &QAction::triggered,
            this, &MainWindow::saveJournal);
    connect(fileMenu->addAction("Загрузить журнал из JSON"), &QAction::triggered,
            this, &MainWindow::loadJournal);
    connect(fileMenu->addAction("Импорт записей из TSV…"), &QAction::triggered,
            this, &MainWindow::importFromTsv);
    const auto saveKeys = QKeySequence(QKeySequence::Save).toString(QKeySequence::NativeText);
    connect(fileMenu->addAction(QStringLiteral("Сохранить сводку (%1)").arg(saveKeys)), &QAction::triggered,
            this, &MainWindow::exportSummary);
    QAction *exitAction = fileMenu->addAction("Выход");
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    QMenu *viewMenu = menuBar()->addMenu("Вид");
    connect(viewMenu->addAction("Погода в городе…"), &QAction::triggered,
            this, &MainWindow::showWeather);
    connect(viewMenu->addAction("Компактный"), &QAction::triggered,
            this, [this] {
                setCompactMode();
                QSettings().setValue(QStringLiteral("window/displayMode"), QStringLiteral("compact"));
            });
    connect(viewMenu->addAction("Развёрнутый"), &QAction::triggered,
            this, [this] {
                setComfortableMode();
                QSettings().setValue(QStringLiteral("window/displayMode"), QStringLiteral("comfortable"));
            });

    QMenu *debugMenu = menuBar()->addMenu("Отладка");
    connect(debugMenu->addAction("Путь к журналу"), &QAction::triggered, this, [this] {
        const auto path = Logger::filePath();
        QMessageBox::information(this, "Диагностический журнал",
            path.isEmpty() ? QStringLiteral("Журнал недоступен.") : path);
    });
    connect(debugMenu->addAction("Заметка: тянуть/фикс."), &QAction::triggered,
            this, &MainWindow::toggleNotePolicy);
    connect(debugMenu->addAction("Дамп политик"), &QAction::triggered,
            this, &MainWindow::dumpSizePolicies);
    connect(debugMenu->addAction("Дамп размеров"), &QAction::triggered,
            this, &MainWindow::dumpSizes);

    QMenu *helpMenu = menuBar()->addMenu("Справка");
    connect(helpMenu->addAction("О программе"), &QAction::triggered, this, [this] {
        QMessageBox::about(this, QStringLiteral("О программе"),
            QStringLiteral("SleepTracker %1\nЖурнал сна и статистика. Учебный сквозной проект Qt/C++.")
                .arg(QCoreApplication::applicationVersion()));
    });
    connect(helpMenu->addAction("Платформа и пути…"), &QAction::triggered, this, [this] {
        QMessageBox info(this);
        info.setWindowTitle("Платформа и пути");
        info.setTextFormat(Qt::PlainText);
        info.setText(PlatformServices::runtimeInfo());
        info.setDetailedText(PlatformServices::pathReport() + QStringLiteral("\n\n")
                             + PlatformServices::encodingReport() + QStringLiteral("\n\n")
                             + PlatformServices::hotkeyHint());
        info.exec();
    });

    QToolBar *toolBar = addToolBar("Главная панель");
    QAction *addAction = toolBar->addAction("Добавить запись");
    connect(addAction, &QAction::triggered, this, &MainWindow::onAddSleepRecord);
    QAction *delAction = toolBar->addAction("Удалить запись");      // ЛР5
    connect(delAction, &QAction::triggered, this, &MainWindow::removeSelected);

    // --- 2. Центральный виджет ---
    m_centralWidget = new QWidget(this);
    setCentralWidget(m_centralWidget);

    m_rootLayout = new QVBoxLayout(m_centralWidget);

    LogLabel *titleLabel = new LogLabel("Дневник сна", m_centralWidget);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    m_rootLayout->addWidget(titleLabel);

    m_recordNotification = new QLabel(QStringLiteral("Запись добавлена в дневник"), m_centralWidget);
    m_recordNotification->setStyleSheet(QStringLiteral(
        "QLabel { background: #e4f4e9; color: #185632; border-radius: 4px; padding: 6px; }"));
    m_recordNotification->setAccessibleName(m_recordNotification->text());
    m_recordNotification->hide();
    m_rootLayout->addWidget(m_recordNotification);
    auto *opacity = new QGraphicsOpacityEffect(m_recordNotification);
    m_recordNotification->setGraphicsEffect(opacity);
    m_notificationAnimation = new QSequentialAnimationGroup(this);
    auto *fadeIn = new QPropertyAnimation(opacity, "opacity");
    fadeIn->setDuration(180);
    fadeIn->setStartValue(0.0);
    fadeIn->setEndValue(1.0);
    fadeIn->setEasingCurve(QEasingCurve::OutQuad);
    m_notificationAnimation->addAnimation(fadeIn);
    m_notificationAnimation->addPause(1300);
    auto *fadeOut = new QPropertyAnimation(opacity, "opacity");
    fadeOut->setDuration(280);
    fadeOut->setStartValue(1.0);
    fadeOut->setEndValue(0.0);
    fadeOut->setEasingCurve(QEasingCurve::InQuad);
    m_notificationAnimation->addAnimation(fadeOut);
    connect(m_notificationAnimation, &QSequentialAnimationGroup::finished,
            m_recordNotification, &QLabel::hide);

    // --- Форма ввода (ЛР4) ---
    auto *formLayout = new QFormLayout();
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(8);

    m_dateEdit      = new AdaptiveLineEdit("Дата", m_centralWidget);
    m_sleepTimeEdit = new AdaptiveLineEdit("Засыпание", m_centralWidget);
    m_wakeTimeEdit  = new AdaptiveLineEdit("Пробуждение", m_centralWidget);

    m_dateEdit->setPlaceholderText("ДД.ММ.ГГГГ");
    m_sleepTimeEdit->setPlaceholderText("ЧЧ:ММ");
    m_wakeTimeEdit->setPlaceholderText("ЧЧ:ММ");
    const QRegularExpression datePattern(QStringLiteral("[0-9]{2}\\.[0-9]{2}\\.[0-9]{4}"));
    const QRegularExpression timePattern(QStringLiteral("([01][0-9]|2[0-3]):[0-5][0-9]"));
    m_dateEdit->setValidator(new QRegularExpressionValidator(datePattern, m_dateEdit));
    for (auto *edit : {m_sleepTimeEdit, m_wakeTimeEdit})
        edit->setValidator(new QRegularExpressionValidator(timePattern, edit));

    auto *dateFilter = new DigitFilter(this, ".");
    auto *timeFilter = new DigitFilter(this, ":");
    m_dateEdit->installEventFilter(dateFilter);
    m_sleepTimeEdit->installEventFilter(timeFilter);
    m_wakeTimeEdit->installEventFilter(timeFilter);
    for (auto *filter : {dateFilter, timeFilter}) {
        connect(filter, &DigitFilter::inputBlocked, this, [this](const QString &reason) {
            statusBar()->showMessage(QStringLiteral("Ввод заблокирован: %1").arg(reason), 3000);
        });
    }

    auto *newKey = new QShortcut(QKeySequence::New, this);
    newKey->setContext(Qt::ApplicationShortcut);
    connect(newKey, &QShortcut::activated, this, [this] { m_dateEdit->setFocus(); });
    auto *saveKey = new QShortcut(QKeySequence::Save, this);
    saveKey->setContext(Qt::ApplicationShortcut);
    connect(saveKey, &QShortcut::activated, this, &MainWindow::exportSummary);
    auto *findKey = new FindShortcut(this);
    qApp->installEventFilter(findKey);
    connect(findKey, &FindShortcut::requested, this, &MainWindow::findRecord, Qt::QueuedConnection);
    auto *editMenu = menuBar()->addMenu("Правка");
    const auto findKeys = QKeySequence(QKeySequence::Find).toString(QKeySequence::NativeText);
    connect(editMenu->addAction(QStringLiteral("Найти запись (%1)").arg(findKeys)), &QAction::triggered,
            this, &MainWindow::findRecord);

    auto addShortRow = [&](const QString &labelText, AdaptiveLineEdit *edit) {
        edit->setHorizontalPolicy(QSizePolicy::Fixed);
        edit->setVerticalPolicy(QSizePolicy::Fixed);
        edit->setMinimumWidth(120);
        auto *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(edit);
        row->addStretch();
        auto *lbl = new QLabel(labelText, m_centralWidget);
        lbl->setBuddy(edit);
        formLayout->addRow(lbl, row);
    };
    addShortRow("&Дата:", m_dateEdit);
    addShortRow("&Засыпание:", m_sleepTimeEdit);
    addShortRow("&Пробуждение:", m_wakeTimeEdit);

    m_noteEdit = new AdaptiveTextEdit("Заметка", m_centralWidget);
    m_noteEdit->setHorizontalPolicy(QSizePolicy::Expanding);
    m_noteEdit->setVerticalPolicy(QSizePolicy::Expanding);
    m_noteEdit->setPlaceholderText("Как спалось, что мешало...");
    m_noteEdit->setMinimumHeight(50);
    formLayout->addRow(QStringLiteral("&Заметка:"), m_noteEdit);

    m_rootLayout->addLayout(formLayout, 1);

    auto *addRow = new QHBoxLayout();
    LogButton *btnAdd = new LogButton("Добавить", m_centralWidget);
    connect(btnAdd, &QPushButton::clicked, this, &MainWindow::onAddSleepRecord);
    addRow->addStretch();
    addRow->addWidget(btnAdd);
    m_rootLayout->addLayout(addRow);

    // --- Таблица на Model-View (ЛР5) ---
    // МОДЕЛЬ: единственный источник данных.
    m_model = new SleepModel(this);
    m_model->setObjectName("sleepModel");
    connect(m_model, &SleepModel::storageError, this, [this](const QString &description) {
        QMessageBox::warning(this, "Ошибка журнала", description);
    }, Qt::QueuedConnection);
    const QString storageError = m_model->openStorage();
    if (storageError.isEmpty())
        qInfo() << "База SQLite открыта, записей:" << m_model->count();
    if (!storageError.isEmpty()) {
        QTimer::singleShot(0, this, [this, storageError] {
            QMessageBox::warning(this, "Ошибка SQLite",
                QStringLiteral("%1\nПока журнал открыт только в памяти. Доступно сохранение в JSON.")
                    .arg(storageError));
        });
    }

    // VIEW: только показывает модель.
    m_table = new QTableView(m_centralWidget);
    m_table->setObjectName("sleepTable");
    auto *proxy = new SleepTableProxy(this);
    proxy->setObjectName("sleepTableProxy");
    m_tableModel = proxy;
    proxy->setSourceModel(m_model);
    proxy->setSortRole(SleepModel::SortRole);
    proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    auto *filter = new QComboBox(m_centralWidget);
    filter->setObjectName("durationFilter");
    filter->addItems({"Все записи", "Меньше 7 ч", "От 7 до 9 ч", "Больше 9 ч"});
    auto *filterLabel = new QLabel("Длительность сна:", m_centralWidget);
    filterLabel->setBuddy(filter);
    auto *filterRow = new QHBoxLayout;
    filterRow->addWidget(filterLabel);
    filterRow->addWidget(filter);
    filterRow->addStretch();
    m_rootLayout->addLayout(filterRow);
    connect(filter, &QComboBox::currentIndexChanged, proxy, &SleepTableProxy::setDurationFilter);
    m_table->setModel(proxy);
    m_table->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    m_table->setSortingEnabled(true);
    m_table->setItemDelegate(new SleepDelegate(m_table));     // родитель = view
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked); // правка двойным кликом
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_rootLayout->addWidget(m_table, 3);

    // Кнопки CRUD под таблицей (пружина справа - ЛР4).
    auto *tableButtons = new QHBoxLayout();
    LogButton *btnRemove = new LogButton("Удалить выбранную", m_centralWidget);
    LogButton *btnClearAll = new LogButton("Очистить все", m_centralWidget);
    connect(btnRemove, &QPushButton::clicked, this, &MainWindow::removeSelected);
    connect(btnClearAll, &QPushButton::clicked, this, &MainWindow::clearAll);
    tableButtons->addWidget(btnRemove);
    tableButtons->addWidget(btnClearAll);
    tableButtons->addStretch();
    m_rootLayout->addLayout(tableButtons);

    // Средние показатели: обновляются по сигналам МОДЕЛИ.
    m_statsLabel = new QLabel(m_centralWidget);
    m_rootLayout->addWidget(m_statsLabel);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &MainWindow::refreshStats);
    connect(m_model, &QAbstractItemModel::rowsRemoved,  this, &MainWindow::refreshStats);
    connect(m_model, &QAbstractItemModel::dataChanged,  this, &MainWindow::refreshStats);
    connect(m_model, &QAbstractItemModel::modelReset,   this, &MainWindow::refreshStats);
    refreshStats();

    // --- График длительности сна (ЛР6) ---
    m_chart = new SleepChartWidget(m_tableModel, m_centralWidget);
    m_chart->setObjectName("sleepChart");
    m_rootLayout->addWidget(m_chart, 2);

    // Клик по столбцу выделяет запись в таблице.
    connect(m_chart, &SleepChartWidget::barClicked, this, [this](int row) {
        m_table->selectRow(row);
        m_table->scrollTo(m_tableModel->index(row, 0));
    });

    // Сглаживание графика переключается из меню «Вид».
    QAction *aaAction = viewMenu->addAction("Сглаживание графика");
    aaAction->setCheckable(true);
    aaAction->setChecked(true);
    connect(aaAction, &QAction::toggled, m_chart, &SleepChartWidget::setAntialiasing);

    m_trackedFields = { m_dateEdit, m_sleepTimeEdit, m_wakeTimeEdit,
                       m_noteEdit, m_table, m_chart };

    // --- 3. Динамические кнопки (ЛР3 + ЛР4) ---
    m_rootLayout->addWidget(new QLabel("Быстрые записи (динамические кнопки):", m_centralWidget));

    m_dynamicButtonsContainer = new QWidget(m_centralWidget);
    m_dynamicButtonsLayout = new QHBoxLayout(m_dynamicButtonsContainer);
    m_dynamicButtonsLayout->setContentsMargins(0, 0, 0, 0);
    m_dynamicButtonsLayout->addStretch();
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
    dynamicControls->addStretch();
    m_rootLayout->addLayout(dynamicControls);

    // --- 4. Статус-бар и ЛР2 ---
    statusBar()->showMessage("Готово к работе");
    m_demoButton = new LogButton("Демо setParent(nullptr)", this);
    statusBar()->addPermanentWidget(m_demoButton.data());
    connect(m_demoButton.data(), &QPushButton::clicked, this, &MainWindow::demoDetaching);

    setComfortableMode();
}

// ================= ЛР5 =================

void MainWindow::removeSelected()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        statusBar()->showMessage("Выберите запись для удаления", 3000);
        qDebug() << "[CRUD] removeSelected: ничего не выбрано";
        return;
    }
    const QPersistentModelIndex record(m_tableModel->mapToSource(rows.first()));
    if (QMessageBox::question(this, "Удаление записи", "Удалить выбранную запись?",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes)
        return;

    if (!record.isValid() || !m_model->removeRecord(record.row()))
        return;
    qInfo() << "Удалена запись сна";
    statusBar()->showMessage("Запись удалена", 3000);
}

void MainWindow::clearAll()
{
    if (m_model->count() == 0)
        return;

    const auto answer = QMessageBox::question(this, "Очистка",
                                              "Удалить все записи?");
    if (answer != QMessageBox::Yes)
        return;

    if (!m_model->clear())
        return;
    qInfo() << "Журнал сна очищен";
    statusBar()->showMessage("Все записи удалены", 3000);
}

void MainWindow::refreshStats()
{
    const int n = m_model->count();
    if (n == 0) {
        m_statsLabel->setText("Записей: 0");
        return;
    }
    m_statsLabel->setText(QString("Записей: %1  |  Средняя длительность сна: %2")
                              .arg(n)
                              .arg(SleepModel::formatDuration(m_model->averageMinutes())));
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
        const QString title = QStringLiteral("Напоминание");
        const QString message = QStringLiteral("Пора спать! Не забудьте внести запись в дневник.");
        if (!m_platform->notify(title, message))
            QMessageBox::information(this, title, message);
        qDebug() << "[TIMER] сработало напоминание";
    });
}

void MainWindow::addQuickRecordButton()
{
    int hours = QRandomGenerator::global()->bounded(4, 12);
    LogButton *btn = new LogButton(QString("Спал %1 ч.").arg(hours), m_dynamicButtonsContainer);
    m_dynamicButtonsLayout->insertWidget(m_dynamicButtonsLayout->count() - 1, btn);

    QMetaObject::Connection conn = connect(btn, &QPushButton::clicked, this, [this, hours]() {
        // ЛР5: запись идёт в модель. Пробуждение 07:00, засыпание = 07:00 минус часы
        // (так длительность в таблице совпадает с названием кнопки).
        SleepRecord rec;
        rec.date = QDate::currentDate();
        rec.wakeTime = QTime(7, 0);
        rec.sleepTime = rec.wakeTime.addSecs(-hours * 3600);
        rec.note = "Быстрая запись";
        if (!m_model->addRecord(rec))
            return;
        showRecordNotification();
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

void MainWindow::showWeather()
{
    if (auto *existing = findChild<QDialog *>("sleepWeather")) {
        existing->show();
        existing->activateWindow();
        return;
    }

    auto *dialog = new QDialog(this);
    dialog->setObjectName("sleepWeather");
    dialog->setWindowTitle("Погода в городе");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QFormLayout(dialog);
    auto *city = new QLineEdit(dialog);
    city->setMaxLength(100);
    city->setText(QSettings().value(QStringLiteral("weather/lastCity")).toString());
    city->setPlaceholderText("Например, Москва");
    auto *fetch = new QPushButton("Обновить погоду", dialog);
    auto *cached = new QPushButton("Показать из кэша", dialog);
    auto *result = new QLabel("Источник данных: Open-Meteo", dialog);
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    layout->addRow("Город", city);
    layout->addRow(fetch, cached);
    layout->addRow(result);
    dialog->setMinimumWidth(420);

    auto *client = new WeatherClient(dialog);
    auto rememberCity = [city] {
        const auto name = city->text().trimmed();
        if (!name.isEmpty())
            QSettings().setValue(QStringLiteral("weather/lastCity"), name);
        return name;
    };
    auto loadCached = [client, rememberCity, result] {
        WeatherData data;
        QString error;
        QDateTime savedAt;
        if (!client->loadFromCache(rememberCity(), &data, &error, &savedAt)) {
            result->setText(error);
            return;
        }
        result->setText(QStringLiteral("%1\nКэш от %2. Источник: Open-Meteo")
                        .arg(data.summary(), savedAt.toLocalTime().toString("dd.MM.yyyy HH:mm")));
    };
    connect(fetch, &QPushButton::clicked, dialog, [client, rememberCity] {
        client->requestWeather(rememberCity());
    });
    connect(cached, &QPushButton::clicked, dialog, loadCached);
    connect(client, &WeatherClient::stageChanged, result, &QLabel::setText);
    connect(client, &WeatherClient::requestFailed, dialog, [result](const QString &error) {
        result->setText(QStringLiteral("%1\nПри отсутствии сети можно открыть сохранённые данные.").arg(error));
    });
    connect(client, &WeatherClient::weatherReceived, dialog, [result](const WeatherData &data, bool) {
        result->setText(QStringLiteral("%1\nИсточник: Open-Meteo").arg(data.summary()));
    });
    dialog->show();
}

QString MainWindow::journalSuffix(JournalFormat format)
{
    switch (format) {
    case JournalFormat::Csv: return QStringLiteral("csv");
    case JournalFormat::Xml: return QStringLiteral("xml");
    case JournalFormat::Json: return QStringLiteral("json");
    }
    return {};
}

QString MainWindow::journalFilter(JournalFormat format)
{
    const auto suffix = journalSuffix(format);
    return QStringLiteral("%1 (*.%2)").arg(suffix.toUpper(), suffix);
}

void MainWindow::exportJournal(JournalFormat format)
{
    const auto path = QFileDialog::getSaveFileName(this, "Экспорт журнала",
        QStringLiteral("sleep-log.%1").arg(journalSuffix(format)), journalFilter(format));
    if (path.isEmpty())
        return;
    QString error;
    bool saved = false;
    switch (format) {
    case JournalFormat::Csv: saved = SleepCsv::save(path, m_model->records(), error); break;
    case JournalFormat::Xml: saved = SleepXml::save(path, m_model->records(), error); break;
    case JournalFormat::Json: saved = SleepStorage::save(path, m_model->records(), error); break;
    }
    if (saved)
        statusBar()->showMessage("Журнал экспортирован", 4000);
    else
        QMessageBox::warning(this, "Ошибка экспорта", error);
}

void MainWindow::importJournal(JournalFormat format)
{
    const auto path = QFileDialog::getOpenFileName(this, "Импорт записей",
        {}, journalFilter(format));
    if (path.isEmpty())
        return;
    QString error;
    std::optional<QList<SleepRecord>> records;
    switch (format) {
    case JournalFormat::Csv: records = SleepCsv::load(path, error); break;
    case JournalFormat::Xml: records = SleepXml::load(path, error); break;
    case JournalFormat::Json: records = SleepStorage::load(path, error); break;
    }
    if (!records) {
        QMessageBox::warning(this, "Ошибка импорта", error);
        return;
    }
    if (m_model->addRecords(*records))
        statusBar()->showMessage(QStringLiteral("Импортировано записей: %1").arg(records->size()), 4000);
}

void MainWindow::saveJournal()
{
    QString error;
    const QString path = SleepStorage::jsonPath();
    if (!SleepStorage::save(path, m_model->records(), error)) {
        qWarning() << "Не удалось создать резервную копию JSON";
        QMessageBox::warning(this, "Не удалось сохранить журнал", error);
        return;
    }
    statusBar()->showMessage(QStringLiteral("Журнал сохранён в %1").arg(path), 4000);
    qInfo() << "Сохранена резервная копия JSON, записей:" << m_model->count();
}

void MainWindow::loadJournal()
{
    QString error;
    const auto records = SleepStorage::load(SleepStorage::jsonPath(), error);
    if (!records) {
        QMessageBox::warning(this, "Не удалось загрузить журнал", error);
        return;
    }
    if (m_model->count() && QMessageBox::question(this, "Загрузить журнал",
        "Заменить текущие записи данными из JSON?") != QMessageBox::Yes)
        return;
    if (!m_model->replaceRecords(*records))
        return;
    statusBar()->showMessage(QStringLiteral("Загружено записей: %1").arg(records->size()), 4000);
}

// Keep file reading off the UI thread; apply the validated data back on the UI thread.
void MainWindow::importFromTsv()
{
    if (m_importThread)
        return;
    const QString path = QFileDialog::getOpenFileName(this, "Импорт записей",
        {}, "Таблица TSV (*.tsv);;Все файлы (*)");
    if (path.isEmpty())
        return;

    auto *dialog = new QProgressDialog("Чтение файла…", "Отмена", 0, 100, this);
    dialog->setAutoClose(false);
    dialog->setAutoReset(false);
    dialog->setMinimumDuration(0);
    dialog->setValue(0);
    auto *thread = new QThread(this);
    auto *worker = new SleepImport;
    m_importThread = thread;
    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, [worker, path, thread] {
        worker->readFile(path);
        thread->quit();
    }, Qt::QueuedConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, thread, dialog] {
        m_importThread = nullptr;
        dialog->deleteLater();
        thread->deleteLater();
    });
    connect(dialog, &QProgressDialog::canceled, thread, &QThread::requestInterruption);
    connect(worker, &SleepImport::progress, dialog, &QProgressDialog::setValue, Qt::QueuedConnection);
    connect(worker, &SleepImport::completed, this,
            [this, dialog](const QList<SleepRecord> &records, const QString &error) {
        if (dialog->wasCanceled())
            return;
        dialog->hide();
        if (!error.isEmpty()) {
            QMessageBox::warning(this, "Ошибка импорта", error);
            return;
        }
        if (!m_model->addRecords(records))
            return;
        statusBar()->showMessage(QStringLiteral("Импортировано записей: %1").arg(records.size()), 4000);
    }, Qt::QueuedConnection);
    thread->start();
}

void MainWindow::exportSummary()
{
    const auto path = QFileDialog::getSaveFileName(this, "Сохранить сводку",
        "sleep-summary.txt", "Текст (*.txt)");
    if (path.isEmpty())
        return;

    QStringList lines{QStringLiteral("Дневник сна"), m_statsLabel->text()};
    for (int row = 0; row < m_model->rowCount(); ++row) {
        QStringList cells;
        for (int col = 0; col < m_model->columnCount(); ++col)
            cells.append(m_model->index(row, col).data().toString());
        lines.append(cells.join(QStringLiteral(" | ")));
    }
    const auto bytes = (lines.join(u'\n') + u'\n').toUtf8();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, "Ошибка сохранения", file.errorString());
        return;
    }
    statusBar()->showMessage("Сводка сохранена", 3000);
}

// Search visible rows from the current selection and wrap around once.
void MainWindow::findRecord()
{
    bool ok = false;
    const auto query = QInputDialog::getText(this, "Найти запись",
        "Введите дату, длительность или часть заметки", QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok || query.isEmpty())
        return;

    const int count = m_tableModel->rowCount();
    const int current = m_table->currentIndex().row();
    for (int offset = 1; offset <= count; ++offset) {
        const int row = (current + offset) % count;
        for (int col = 0; col < m_tableModel->columnCount(); ++col) {
            const auto index = m_tableModel->index(row, col);
            if (index.data().toString().contains(query, Qt::CaseInsensitive)) {
                m_table->setCurrentIndex(index);
                m_table->selectRow(row);
                m_table->scrollTo(index);
                m_table->setFocus();
                return;
            }
        }
    }
    QMessageBox::information(this, "Найти запись", "Совпадений нет.");
}

void MainWindow::onAddSleepRecord()
{
    // ЛР5: настоящая валидация формата (раньше проверялась только пустота).
    const QDate date = QDate::fromString(m_dateEdit->text().trimmed(), "dd.MM.yyyy");
    const QTime sleep = QTime::fromString(m_sleepTimeEdit->text().trimmed(), "HH:mm");
    const QTime wake = QTime::fromString(m_wakeTimeEdit->text().trimmed(), "HH:mm");

    if (!m_dateEdit->hasAcceptableInput() || !m_sleepTimeEdit->hasAcceptableInput()
        || !m_wakeTimeEdit->hasAcceptableInput() || !date.isValid() || !sleep.isValid() || !wake.isValid()) {
        qWarning() << "Добавление отклонено: проверьте дату и время";
        QMessageBox::warning(this, "Ошибка",
                             "Проверьте формат:\nдата - ДД.ММ.ГГГГ, время - ЧЧ:ММ");
        return;
    }

    SleepRecord rec;
    rec.date = date;
    rec.sleepTime = sleep;
    rec.wakeTime = wake;
    rec.note = m_noteEdit->toPlainText().trimmed();
    if (!m_model->addRecord(rec))
        return;
    qInfo() << "Добавлена запись сна";
    showRecordNotification();

    m_dateEdit->clear();
    m_sleepTimeEdit->clear();
    m_wakeTimeEdit->clear();
    m_noteEdit->clear();

    statusBar()->showMessage("Запись успешно добавлена", 3000);
}

void MainWindow::showRecordNotification()
{
    m_notificationAnimation->stop();
    m_recordNotification->show();
    m_notificationAnimation->start();
}

// The detached widget loses its Qt owner; destroy it within this demonstration.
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
