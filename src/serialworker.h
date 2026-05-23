#ifndef SERIALWORKER_H
#define SERIALWORKER_H

#include <QObject>
#include <QSerialPort>
#include <QByteArray>
#include <QList>

struct DataPoint {
    double timestamp;
    double temperature;
    double pressure;
};

QT_BEGIN_NAMESPACE
Q_DECLARE_METATYPE(DataPoint)
Q_DECLARE_METATYPE(QList<DataPoint>)
QT_END_NAMESPACE

class QTimer;

class SerialWorker : public QObject
{
    Q_OBJECT

public:
    explicit SerialWorker(QObject *parent = nullptr);
    ~SerialWorker() override;

public slots:
    void openPort(const QString &portName, int baudRate);
    void closePort();

signals:
    void dataBatch(const QList<DataPoint> &batch);
    void error(const QString &message);
    void portOpened();
    void portClosed();

private slots:
    void onReadyRead();
    void onBatchTimer();
    void onError(QSerialPort::SerialPortError error);

private:
    void processBuffer();

    QSerialPort *m_serial;
    QByteArray m_buffer;
    QList<DataPoint> m_pendingBatch;
    QTimer *m_batchTimer;

    static constexpr int MAX_BATCH_SIZE = 200;
    static constexpr int BATCH_INTERVAL_MS = 50;
};

#endif
