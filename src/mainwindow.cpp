#include "mainwindow.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QMessageBox>
#include <QStatusBar>
#include <QSerialPortInfo>
#include <QDateTime>
#include <QThread>
#include <QMetaObject>
#include <QFile>
#include <QFileDialog>
#include <QSlider>
#include <QTextStream>

#include "qcustomplot.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_portCombo(nullptr)
    , m_baudCombo(nullptr)
    , m_openBtn(nullptr)
    , m_closeBtn(nullptr)
    , m_statusLabel(nullptr)
    , m_temperatureLabel(nullptr)
    , m_pressureLabel(nullptr)
    , m_plot(nullptr)
    , m_plotTimer(nullptr)
    , m_workerThread(nullptr)
    , m_worker(nullptr)
    , m_recordBtn(nullptr)
    , m_recordFile(nullptr)
    , m_recording(false)
    , m_playbackGroup(nullptr)
    , m_playbackOpenBtn(nullptr)
    , m_playbackPlayBtn(nullptr)
    , m_playbackStopBtn(nullptr)
    , m_playbackSpeedCombo(nullptr)
    , m_playbackSlider(nullptr)
    , m_playbackTimeLabel(nullptr)
    , m_playbackTimer(nullptr)
    , m_playbackIndex(0)
    , m_playbackStartTime(0.0)
    , m_playbackSpeed(1.0)
    , m_playbackPlaying(false)
    , m_playbackSeeking(false)
    , m_playbackLastTickSec(0.0)
    , m_playbackTotalDuration(0.0)
    , m_startTime(0.0)
    , m_maxPoints(500)
    , m_lastTemp(0.0)
    , m_lastPress(0.0)
    , m_hasData(false)
    , m_inPlaybackMode(false)
{
    qRegisterMetaType<DataPoint>("DataPoint");
    qRegisterMetaType<QList<DataPoint>>("QList<DataPoint>");

    setupUi();
    setupPlot();
    setupWorker();
    refreshPorts();
}

MainWindow::~MainWindow()
{
    if (m_playbackTimer)
        m_playbackTimer->stop();
    stopRecording();
    if (m_workerThread) {
        QMetaObject::invokeMethod(m_worker, "closePort", Qt::BlockingQueuedConnection);
        m_workerThread->quit();
        m_workerThread->wait();
        delete m_worker;
        delete m_workerThread;
    }
}

void MainWindow::setupUi()
{
    auto *central = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(central);

    auto *controlBox = new QGroupBox(tr("Serial Port"), central);
    auto *controlLayout = new QHBoxLayout(controlBox);

    controlLayout->addWidget(new QLabel(tr("Port:"), controlBox));
    m_portCombo = new QComboBox(controlBox);
    m_portCombo->setMinimumWidth(120);
    controlLayout->addWidget(m_portCombo);

    auto *refreshBtn = new QPushButton(tr("Refresh"), controlBox);
    controlLayout->addWidget(refreshBtn);
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::refreshPorts);

    controlLayout->addSpacing(20);

    controlLayout->addWidget(new QLabel(tr("Baud:"), controlBox));
    m_baudCombo = new QComboBox(controlBox);
    const QList<qint32> baudRates = { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600 };
    for (qint32 b : baudRates)
        m_baudCombo->addItem(QString::number(b), b);
    m_baudCombo->setCurrentText("115200");
    controlLayout->addWidget(m_baudCombo);

    controlLayout->addSpacing(20);

    m_openBtn = new QPushButton(tr("Open"), controlBox);
    m_closeBtn = new QPushButton(tr("Close"), controlBox);
    m_closeBtn->setEnabled(false);
    controlLayout->addWidget(m_openBtn);
    controlLayout->addWidget(m_closeBtn);
    connect(m_openBtn, &QPushButton::clicked, this, &MainWindow::onOpenClicked);
    connect(m_closeBtn, &QPushButton::clicked, this, &MainWindow::onCloseClicked);

    controlLayout->addStretch();

    auto *dataBox = new QGroupBox(tr("Current Data"), central);
    auto *dataLayout = new QHBoxLayout(dataBox);
    m_temperatureLabel = new QLabel(tr("Temperature: -- °C"), dataBox);
    m_pressureLabel = new QLabel(tr("Pressure: -- Pa"), dataBox);
    m_temperatureLabel->setMinimumWidth(180);
    m_pressureLabel->setMinimumWidth(180);
    dataLayout->addWidget(m_temperatureLabel);
    dataLayout->addWidget(m_pressureLabel);
    dataLayout->addStretch();

    auto *recordBox = new QGroupBox(tr("Recording"), central);
    auto *recordLayout = new QHBoxLayout(recordBox);
    m_recordBtn = new QPushButton(tr("Record"), recordBox);
    m_recordBtn->setCheckable(true);
    recordLayout->addWidget(m_recordBtn);
    recordLayout->addStretch();
    connect(m_recordBtn, &QPushButton::clicked, this, &MainWindow::onRecordClicked);

    m_playbackGroup = new QGroupBox(tr("Playback"), central);
    auto *playLayout = new QHBoxLayout(m_playbackGroup);

    m_playbackOpenBtn = new QPushButton(tr("Open Log..."), m_playbackGroup);
    playLayout->addWidget(m_playbackOpenBtn);
    connect(m_playbackOpenBtn, &QPushButton::clicked, this, &MainWindow::onPlaybackOpenClicked);

    m_playbackPlayBtn = new QPushButton(tr("Play"), m_playbackGroup);
    m_playbackPlayBtn->setEnabled(false);
    playLayout->addWidget(m_playbackPlayBtn);
    connect(m_playbackPlayBtn, &QPushButton::clicked, this, &MainWindow::onPlaybackPlayClicked);

    m_playbackStopBtn = new QPushButton(tr("Stop"), m_playbackGroup);
    m_playbackStopBtn->setEnabled(false);
    playLayout->addWidget(m_playbackStopBtn);
    connect(m_playbackStopBtn, &QPushButton::clicked, this, &MainWindow::onPlaybackStopClicked);

    playLayout->addSpacing(10);
    playLayout->addWidget(new QLabel(tr("Speed:"), m_playbackGroup));
    m_playbackSpeedCombo = new QComboBox(m_playbackGroup);
    const QList<double> speeds = { 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    for (double s : speeds)
        m_playbackSpeedCombo->addItem(QString("%1x").arg(s), s);
    m_playbackSpeedCombo->setCurrentIndex(1);
    playLayout->addWidget(m_playbackSpeedCombo);
    connect(m_playbackSpeedCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onPlaybackSpeedChanged);

    playLayout->addSpacing(10);
    m_playbackTimeLabel = new QLabel(tr("0.0 / 0.0 s"), m_playbackGroup);
    m_playbackTimeLabel->setMinimumWidth(120);
    playLayout->addWidget(m_playbackTimeLabel);

    m_playbackSlider = new QSlider(Qt::Horizontal, m_playbackGroup);
    m_playbackSlider->setRange(0, 10000);
    m_playbackSlider->setValue(0);
    m_playbackSlider->setEnabled(false);
    playLayout->addWidget(m_playbackSlider, 1);
    connect(m_playbackSlider, &QSlider::sliderPressed,
            this, &MainWindow::onPlaybackSliderPressed);
    connect(m_playbackSlider, &QSlider::sliderReleased,
            this, &MainWindow::onPlaybackSliderReleased);
    connect(m_playbackSlider, &QSlider::sliderMoved,
            this, &MainWindow::onPlaybackSliderMoved);

    m_plot = new QCustomPlot(central);

    mainLayout->addWidget(controlBox);
    mainLayout->addWidget(dataBox);
    mainLayout->addWidget(recordBox);
    mainLayout->addWidget(m_playbackGroup);
    mainLayout->addWidget(m_plot, 1);

    setCentralWidget(central);
    resize(1000, 720);

    m_statusLabel = new QLabel(tr("Ready"), this);
    statusBar()->addWidget(m_statusLabel);
}

void MainWindow::setupPlot()
{
    m_plot->addGraph();
    m_plot->graph(0)->setPen(QPen(Qt::red));
    m_plot->graph(0)->setName(tr("Temperature (°C)"));

    m_plot->addGraph();
    m_plot->graph(1)->setPen(QPen(Qt::blue));
    m_plot->graph(1)->setName(tr("Pressure (Pa)"));

    m_plot->xAxis->setLabel(tr("Time (s)"));
    m_plot->yAxis->setLabel(tr("Temperature (°C)"));
    m_plot->xAxis->setRange(0, 60);
    m_plot->yAxis->setRange(-20, 120);

    m_plot->legend->setVisible(true);
    m_plot->legend->setFont(QFont("Helvetica", 9));
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);

    m_plotTimer = new QTimer(this);
    m_plotTimer->setInterval(33);
    connect(m_plotTimer, &QTimer::timeout, this, &MainWindow::onPlotTimer);
    m_plotTimer->start();

    m_playbackTimer = new QTimer(this);
    m_playbackTimer->setInterval(33);
    connect(m_playbackTimer, &QTimer::timeout, this, &MainWindow::onPlaybackTimer);
}

void MainWindow::setupWorker()
{
    m_workerThread = new QThread(this);
    m_worker = new SerialWorker();
    m_worker->moveToThread(m_workerThread);

    connect(m_worker, &SerialWorker::dataBatch,
            this, &MainWindow::onDataBatch, Qt::QueuedConnection);
    connect(m_worker, &SerialWorker::error,
            this, &MainWindow::onWorkerError, Qt::QueuedConnection);
    connect(m_worker, &SerialWorker::portOpened,
            this, &MainWindow::onPortOpened, Qt::QueuedConnection);
    connect(m_worker, &SerialWorker::portClosed,
            this, &MainWindow::onPortClosed, Qt::QueuedConnection);

    m_workerThread->start();
}

void MainWindow::refreshPorts()
{
    m_portCombo->clear();
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        QString label = info.portName();
        if (!info.description().isEmpty())
            label += QStringLiteral(" (%1)").arg(info.description());
        m_portCombo->addItem(label, info.portName());
    }
    if (m_portCombo->count() == 0)
        m_portCombo->addItem(tr("No ports detected"), QString());
}

void MainWindow::onOpenClicked()
{
    if (m_inPlaybackMode) {
        QMessageBox::information(this, tr("Info"),
                                 tr("Stop playback before opening a serial port."));
        return;
    }

    const QString portName = m_portCombo->currentData().toString();
    if (portName.isEmpty()) {
        QMessageBox::warning(this, tr("Error"), tr("Please select a valid serial port."));
        return;
    }

    m_pendingData.clear();
    m_temperatureData.clear();
    m_pressureData.clear();
    m_startTime = 0.0;
    m_hasData = false;

    const int baudRate = m_baudCombo->currentData().toInt();
    QMetaObject::invokeMethod(m_worker, "openPort", Qt::QueuedConnection,
                              Q_ARG(QString, portName), Q_ARG(int, baudRate));

    m_statusLabel->setText(tr("Opening %1 @ %2 bps ...").arg(portName).arg(baudRate));
}

void MainWindow::onCloseClicked()
{
    QMetaObject::invokeMethod(m_worker, "closePort", Qt::QueuedConnection);
    stopRecording();
}

void MainWindow::onPortOpened()
{
    m_openBtn->setEnabled(false);
    m_closeBtn->setEnabled(true);
    m_portCombo->setEnabled(false);
    m_baudCombo->setEnabled(false);
    m_statusLabel->setText(tr("Port opened — streaming"));
}

void MainWindow::onPortClosed()
{
    m_openBtn->setEnabled(true);
    m_closeBtn->setEnabled(false);
    m_portCombo->setEnabled(true);
    m_baudCombo->setEnabled(true);
    m_statusLabel->setText(tr("Port closed"));
    stopRecording();
}

void MainWindow::onDataBatch(const QList<DataPoint> &batch)
{
    m_pendingData.append(batch);
    if (m_recording)
        appendRecording(batch);
}

void MainWindow::onWorkerError(const QString &message)
{
    QMessageBox::critical(this, tr("Serial Error"), message);
}

void MainWindow::onPlotTimer()
{
    if (m_inPlaybackMode)
        return;

    if (m_pendingData.isEmpty() && !m_hasData)
        return;

    if (!m_pendingData.isEmpty()) {
        for (const DataPoint &dp : m_pendingData) {
            if (m_startTime == 0.0)
                m_startTime = dp.timestamp;
            const double t = dp.timestamp - m_startTime;
            m_temperatureData.append(qMakePair(t, dp.temperature));
            m_pressureData.append(qMakePair(t, dp.pressure));
            m_lastTemp = dp.temperature;
            m_lastPress = dp.pressure;
            m_hasData = true;
        }
        m_pendingData.clear();

        while (m_temperatureData.size() > m_maxPoints)
            m_temperatureData.removeFirst();
        while (m_pressureData.size() > m_maxPoints)
            m_pressureData.removeFirst();

        updatePlotData();

        m_temperatureLabel->setText(tr("Temperature: %1 °C").arg(m_lastTemp, 0, 'f', 2));
        m_pressureLabel->setText(tr("Pressure: %1 Pa").arg(m_lastPress, 0, 'f', 2));
    }
}

void MainWindow::updatePlotData()
{
    QVector<double> xs, ys;
    xs.reserve(m_temperatureData.size());
    ys.reserve(m_temperatureData.size());
    for (const auto &p : m_temperatureData) {
        xs.append(p.first);
        ys.append(p.second);
    }
    m_plot->graph(0)->setData(xs, ys);

    xs.clear();
    ys.clear();
    xs.reserve(m_pressureData.size());
    ys.reserve(m_pressureData.size());
    for (const auto &p : m_pressureData) {
        xs.append(p.first);
        ys.append(p.second);
    }
    m_plot->graph(1)->setData(xs, ys);

    m_plot->xAxis->rescale(true);
    m_plot->yAxis->rescale(true);
    m_plot->replot();
}

void MainWindow::onRecordClicked()
{
    if (m_recordBtn->isChecked())
        startRecording();
    else
        stopRecording();
}

void MainWindow::startRecording()
{
    if (m_recording)
        return;

    const QString defaultName = QStringLiteral("log_%1.csv")
        .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"));
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Save Log"), defaultName, tr("CSV Files (*.csv)"));
    if (filePath.isEmpty()) {
        m_recordBtn->blockSignals(true);
        m_recordBtn->setChecked(false);
        m_recordBtn->blockSignals(false);
        return;
    }

    m_recordFile = new QFile(filePath, this);
    if (!m_recordFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Error"),
                             tr("Cannot open file for recording: %1").arg(filePath));
        m_recordBtn->blockSignals(true);
        m_recordBtn->setChecked(false);
        m_recordBtn->blockSignals(false);
        delete m_recordFile;
        m_recordFile = nullptr;
        return;
    }

    QTextStream out(m_recordFile);
    out << "# timestamp,temperature,pressure\n";
    out.flush();

    m_recording = true;
    m_recordBtn->setText(tr("Stop Recording"));
    m_statusLabel->setText(tr("Recording to %1").arg(filePath));
}

void MainWindow::stopRecording()
{
    if (!m_recording) {
        m_recordBtn->blockSignals(true);
        m_recordBtn->setChecked(false);
        m_recordBtn->blockSignals(false);
        m_recordBtn->setText(tr("Record"));
        return;
    }

    m_recording = false;
    if (m_recordFile) {
        m_recordFile->close();
        delete m_recordFile;
        m_recordFile = nullptr;
    }
    m_recordBtn->blockSignals(true);
    m_recordBtn->setChecked(false);
    m_recordBtn->blockSignals(false);
    m_recordBtn->setText(tr("Record"));
    m_statusLabel->setText(tr("Recording stopped"));
}

void MainWindow::appendRecording(const QList<DataPoint> &batch)
{
    if (!m_recordFile || !m_recording)
        return;

    QTextStream out(m_recordFile);
    for (const DataPoint &dp : batch) {
        out << dp.timestamp << ','
            << dp.temperature << ','
            << dp.pressure << '\n';
    }
    out.flush();
}

void MainWindow::onPlaybackOpenClicked()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this, tr("Open Log File"), QString(), tr("CSV Files (*.csv);;All Files (*)"));
    if (filePath.isEmpty())
        return;
    loadPlaybackFile(filePath);
}

void MainWindow::loadPlaybackFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Error"),
                             tr("Cannot open file: %1").arg(filePath));
        return;
    }

    QList<DataPoint> loaded;
    QByteArray buffer;
    while (!file.atEnd()) {
        buffer = file.readLine().trimmed();
        if (buffer.isEmpty() || buffer.startsWith('#'))
            continue;

        const QString str = QString::fromUtf8(buffer);
        const QStringList parts = str.split(',', Qt::SkipEmptyParts);
        if (parts.size() < 3)
            continue;

        bool ok = false;
        double timestamp = parts.at(0).toDouble(&ok);
        if (!ok) {
            QDateTime dt = QDateTime::fromString(parts.at(0).trimmed(), Qt::ISODate);
            if (!dt.isValid())
                dt = QDateTime::fromString(parts.at(0).trimmed(),
                                           QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz"));
            if (dt.isValid())
                timestamp = dt.toMSecsSinceEpoch() / 1000.0;
            else
                continue;
        }

        double temperature = parts.at(1).trimmed().toDouble(&ok);
        if (!ok) continue;
        double pressure = parts.at(2).trimmed().toDouble(&ok);
        if (!ok) continue;

        loaded.append({timestamp, temperature, pressure});
    }
    file.close();

    if (loaded.isEmpty()) {
        QMessageBox::warning(this, tr("Error"),
                             tr("No valid data found in file."));
        return;
    }

    m_playbackData = loaded;
    m_playbackIndex = 0;
    m_playbackStartTime = m_playbackData.first().timestamp;
    m_playbackTotalDuration = m_playbackData.last().timestamp - m_playbackStartTime;

    m_playbackSlider->blockSignals(true);
    m_playbackSlider->setValue(0);
    m_playbackSlider->blockSignals(false);

    m_playbackPlayBtn->setEnabled(true);
    m_playbackStopBtn->setEnabled(false);
    m_playbackSlider->setEnabled(true);

    m_temperatureData.clear();
    m_pressureData.clear();
    m_temperatureData.append(qMakePair(0.0, m_playbackData.first().temperature));
    m_pressureData.append(qMakePair(0.0, m_playbackData.first().pressure));
    m_lastTemp = m_playbackData.first().temperature;
    m_lastPress = m_playbackData.first().pressure;
    m_hasData = true;

    updatePlotData();
    m_temperatureLabel->setText(tr("Temperature: %1 °C").arg(m_lastTemp, 0, 'f', 2));
    m_pressureLabel->setText(tr("Pressure: %1 Pa").arg(m_lastPress, 0, 'f', 2));
    m_playbackTimeLabel->setText(tr("0.0 / %1 s").arg(m_playbackTotalDuration, 0, 'f', 1));

    m_statusLabel->setText(tr("Loaded %1: %2 data points, %3 s")
                               .arg(filePath)
                               .arg(m_playbackData.size())
                               .arg(m_playbackTotalDuration, 0, 'f', 1));
}

void MainWindow::onPlaybackPlayClicked()
{
    if (m_playbackData.isEmpty())
        return;

    if (m_playbackPlaying) {
        m_playbackPlaying = false;
        m_playbackTimer->stop();
        m_playbackPlayBtn->setText(tr("Play"));
        m_statusLabel->setText(tr("Playback paused"));
        return;
    }

    if (m_playbackIndex >= m_playbackData.size() - 1) {
        m_playbackIndex = 0;
        m_temperatureData.clear();
        m_pressureData.clear();
    }

    m_inPlaybackMode = true;
    m_playbackPlaying = true;
    m_playbackLastTickSec = 0.0;
    m_playbackStartTime = m_playbackData.first().timestamp;
    m_playbackSpeed = m_playbackSpeedCombo->currentData().toDouble();

    m_playbackPlayBtn->setText(tr("Pause"));
    m_playbackStopBtn->setEnabled(true);
    m_playbackTimer->start();

    m_statusLabel->setText(tr("Playing back at %1x speed").arg(m_playbackSpeed));
}

void MainWindow::onPlaybackStopClicked()
{
    m_playbackPlaying = false;
    m_playbackTimer->stop();
    m_playbackIndex = 0;
    m_inPlaybackMode = false;

    m_playbackPlayBtn->setText(tr("Play"));
    m_playbackStopBtn->setEnabled(false);

    if (!m_playbackData.isEmpty()) {
        m_temperatureData.clear();
        m_pressureData.clear();
        m_temperatureData.append(qMakePair(0.0, m_playbackData.first().temperature));
        m_pressureData.append(qMakePair(0.0, m_playbackData.first().pressure));
        m_lastTemp = m_playbackData.first().temperature;
        m_lastPress = m_playbackData.first().pressure;

        m_playbackSlider->blockSignals(true);
        m_playbackSlider->setValue(0);
        m_playbackSlider->blockSignals(false);

        updatePlotData();
        m_playbackTimeLabel->setText(tr("0.0 / %1 s").arg(m_playbackTotalDuration, 0, 'f', 1));
    }

    m_statusLabel->setText(tr("Playback stopped"));
}

void MainWindow::onPlaybackSpeedChanged(int index)
{
    Q_UNUSED(index);
    m_playbackSpeed = m_playbackSpeedCombo->currentData().toDouble();
    if (m_playbackPlaying)
        m_statusLabel->setText(tr("Playing back at %1x speed").arg(m_playbackSpeed));
}

void MainWindow::onPlaybackSliderPressed()
{
    m_playbackSeeking = true;
    if (m_playbackPlaying) {
        m_playbackPlaying = false;
        m_playbackTimer->stop();
        m_playbackPlayBtn->setText(tr("Play"));
    }
}

void MainWindow::onPlaybackSliderReleased()
{
    m_playbackSeeking = false;
    const int value = m_playbackSlider->value();
    const double fraction = double(value) / double(m_playbackSlider->maximum());
    const double targetTimestamp = m_playbackData.first().timestamp
                                   + fraction * m_playbackTotalDuration;

    int idx = 0;
    while (idx < m_playbackData.size()
           && m_playbackData.at(idx).timestamp < targetTimestamp)
        ++idx;
    m_playbackIndex = qMin(idx, m_playbackData.size() - 1);

    renderPlaybackFrame();
}

void MainWindow::onPlaybackSliderMoved(int value)
{
    if (!m_playbackSeeking)
        return;
    if (m_playbackData.isEmpty())
        return;

    const double fraction = double(value) / double(m_playbackSlider->maximum());
    const double targetTimestamp = m_playbackData.first().timestamp
                                   + fraction * m_playbackTotalDuration;

    int idx = 0;
    while (idx < m_playbackData.size()
           && m_playbackData.at(idx).timestamp < targetTimestamp)
        ++idx;
    m_playbackIndex = qMin(idx, m_playbackData.size() - 1);

    renderPlaybackFrame();
}

void MainWindow::onPlaybackTimer()
{
    if (!m_playbackPlaying || m_playbackData.isEmpty())
        return;

    const double intervalSec = m_playbackTimer->interval() / 1000.0;
    const double wallDelta = intervalSec * m_playbackSpeed;

    const double firstTs = m_playbackData.first().timestamp;
    const double currentTs = m_playbackData.at(m_playbackIndex).timestamp;
    double targetTs = currentTs + wallDelta;
    const double endTs = m_playbackData.last().timestamp;

    if (targetTs > endTs)
        targetTs = endTs;

    QList<QPair<double, double>> tempBatch, pressBatch;

    while (m_playbackIndex < m_playbackData.size()
           && m_playbackData.at(m_playbackIndex).timestamp <= targetTs) {
        const DataPoint &dp = m_playbackData.at(m_playbackIndex);
        const double t = dp.timestamp - firstTs;
        tempBatch.append(qMakePair(t, dp.temperature));
        pressBatch.append(qMakePair(t, dp.pressure));
        m_lastTemp = dp.temperature;
        m_lastPress = dp.pressure;
        ++m_playbackIndex;
    }

    if (!tempBatch.isEmpty()) {
        for (const auto &p : tempBatch)
            m_temperatureData.append(p);
        for (const auto &p : pressBatch)
            m_pressureData.append(p);

        while (m_temperatureData.size() > m_maxPoints)
            m_temperatureData.removeFirst();
        while (m_pressureData.size() > m_maxPoints)
            m_pressureData.removeFirst();

        updatePlotData();
        m_temperatureLabel->setText(tr("Temperature: %1 °C").arg(m_lastTemp, 0, 'f', 2));
        m_pressureLabel->setText(tr("Pressure: %1 Pa").arg(m_lastPress, 0, 'f', 2));
    }

    const double currentPos = m_playbackData.at(qMin(m_playbackIndex, m_playbackData.size() - 1)).timestamp
                              - firstTs;
    const int sliderPos = int(double(m_playbackSlider->maximum())
                              * (currentPos / m_playbackTotalDuration));
    m_playbackSlider->blockSignals(true);
    m_playbackSlider->setValue(sliderPos);
    m_playbackSlider->blockSignals(false);

    m_playbackTimeLabel->setText(tr("%1 / %2 s")
                                     .arg(currentPos, 0, 'f', 1)
                                     .arg(m_playbackTotalDuration, 0, 'f', 1));

    if (m_playbackIndex >= m_playbackData.size()) {
        m_playbackPlaying = false;
        m_playbackTimer->stop();
        m_playbackPlayBtn->setText(tr("Play"));
        m_statusLabel->setText(tr("Playback finished"));
    }
}

void MainWindow::renderPlaybackFrame()
{
    if (m_playbackData.isEmpty())
        return;

    const double firstTs = m_playbackData.first().timestamp;
    const DataPoint &dp = m_playbackData.at(m_playbackIndex);
    const double currentPos = dp.timestamp - firstTs;

    m_temperatureData.clear();
    m_pressureData.clear();

    const double windowSpan = qMin(m_playbackTotalDuration, 60.0);
    const double winStart = qMax(0.0, currentPos - windowSpan);

    for (int i = 0; i <= m_playbackIndex && i < m_playbackData.size(); ++i) {
        const DataPoint &p = m_playbackData.at(i);
        const double t = p.timestamp - firstTs;
        if (t >= winStart) {
            m_temperatureData.append(qMakePair(t, p.temperature));
            m_pressureData.append(qMakePair(t, p.pressure));
        }
    }

    m_lastTemp = dp.temperature;
    m_lastPress = dp.pressure;

    updatePlotData();
    m_temperatureLabel->setText(tr("Temperature: %1 °C").arg(m_lastTemp, 0, 'f', 2));
    m_pressureLabel->setText(tr("Pressure: %1 Pa").arg(m_lastPress, 0, 'f', 2));
    m_playbackTimeLabel->setText(tr("%1 / %2 s")
                                     .arg(currentPos, 0, 'f', 1)
                                     .arg(m_playbackTotalDuration, 0, 'f', 1));
}
