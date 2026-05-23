#include "serialworker.h"

#include <QDateTime>
#include <QTimer>

SerialWorker::SerialWorker(QObject *parent)
    : QObject(parent)
    , m_serial(new QSerialPort(this))
    , m_batchTimer(new QTimer(this))
{
    m_batchTimer->setInterval(BATCH_INTERVAL_MS);
    connect(m_batchTimer, &QTimer::timeout, this, &SerialWorker::onBatchTimer);

    connect(m_serial, &QSerialPort::readyRead, this, &SerialWorker::onReadyRead);
    connect(m_serial, &QSerialPort::errorOccurred, this, &SerialWorker::onError);
}

SerialWorker::~SerialWorker()
{
    closePort();
}

void SerialWorker::openPort(const QString &portName, int baudRate)
{
    if (m_serial->isOpen())
        m_serial->close();

    m_serial->setPortName(portName);
    m_serial->setBaudRate(baudRate);
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadOnly)) {
        emit error(tr("Could not open port %1: %2").arg(portName, m_serial->errorString()));
        return;
    }

    m_buffer.clear();
    m_pendingBatch.clear();
    m_batchTimer->start();
    emit portOpened();
}

void SerialWorker::closePort()
{
    m_batchTimer->stop();

    if (!m_pendingBatch.isEmpty()) {
        emit dataBatch(m_pendingBatch);
        m_pendingBatch.clear();
    }

    if (m_serial->isOpen())
        m_serial->close();

    emit portClosed();
}

void SerialWorker::onReadyRead()
{
    m_buffer.append(m_serial->readAll());
    processBuffer();
}

void SerialWorker::processBuffer()
{
    for (;;) {
        int idx = -1;
        for (int i = 0; i < m_buffer.size(); ++i) {
            if (m_buffer.at(i) == '\n' || m_buffer.at(i) == '\r') {
                idx = i;
                break;
            }
        }
        if (idx < 0)
            break;

        QByteArray line = m_buffer.left(idx).trimmed();
        while (idx < m_buffer.size() && (m_buffer.at(idx) == '\n' || m_buffer.at(idx) == '\r'))
            ++idx;
        m_buffer.remove(0, idx);

        if (line.isEmpty())
            continue;

        const QString str = QString::fromUtf8(line).trimmed();
        if (str.startsWith(QLatin1Char('#')))
            continue;

        const QStringList parts = str.split(QLatin1Char(','), Qt::SkipEmptyParts);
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

        m_pendingBatch.append({timestamp, temperature, pressure});

        if (m_pendingBatch.size() >= MAX_BATCH_SIZE) {
            emit dataBatch(m_pendingBatch);
            m_pendingBatch.clear();
        }
    }
}

void SerialWorker::onBatchTimer()
{
    if (!m_pendingBatch.isEmpty()) {
        emit dataBatch(m_pendingBatch);
        m_pendingBatch.clear();
    }
}

void SerialWorker::onError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError)
        return;
    emit error(m_serial->errorString());
    if (error == QSerialPort::ResourceError) {
        closePort();
    }
}
