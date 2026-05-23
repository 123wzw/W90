#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QList>
#include <QPair>
#include <QTimer>

#include "serialworker.h"

class QComboBox;
class QPushButton;
class QLabel;
class QCustomPlot;
class QThread;
class QFile;
class QSlider;
class QGroupBox;
class QLineEdit;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void refreshPorts();
    void onOpenClicked();
    void onCloseClicked();
    void onDataBatch(const QList<DataPoint> &batch);
    void onWorkerError(const QString &message);
    void onPortOpened();
    void onPortClosed();
    void onPlotTimer();

    void onRecordClicked();
    void onPlaybackOpenClicked();
    void onPlaybackPlayClicked();
    void onPlaybackStopClicked();
    void onPlaybackSpeedChanged(int index);
    void onPlaybackSliderPressed();
    void onPlaybackSliderReleased();
    void onPlaybackSliderMoved(int value);
    void onPlaybackTimer();

private:
    void setupUi();
    void setupPlot();
    void setupWorker();
    void appendRecording(const QList<DataPoint> &batch);
    void startRecording();
    void stopRecording();
    void loadPlaybackFile(const QString &filePath);
    void updatePlaybackRange();
    void renderPlaybackFrame();
    void updatePlotData();

    QComboBox *m_portCombo;
    QComboBox *m_baudCombo;
    QPushButton *m_openBtn;
    QPushButton *m_closeBtn;
    QLabel *m_statusLabel;
    QLabel *m_temperatureLabel;
    QLabel *m_pressureLabel;
    QCustomPlot *m_plot;
    QTimer *m_plotTimer;

    QThread *m_workerThread;
    SerialWorker *m_worker;

    QPushButton *m_recordBtn;
    QFile *m_recordFile;
    bool m_recording;

    QGroupBox *m_playbackGroup;
    QPushButton *m_playbackOpenBtn;
    QPushButton *m_playbackPlayBtn;
    QPushButton *m_playbackStopBtn;
    QComboBox *m_playbackSpeedCombo;
    QSlider *m_playbackSlider;
    QLabel *m_playbackTimeLabel;
    QTimer *m_playbackTimer;

    QList<DataPoint> m_playbackData;
    int m_playbackIndex;
    double m_playbackStartTime;
    double m_playbackSpeed;
    bool m_playbackPlaying;
    bool m_playbackSeeking;
    double m_playbackLastTickSec;
    double m_playbackTotalDuration;

    QList<DataPoint> m_pendingData;
    QList<QPair<double, double>> m_temperatureData;
    QList<QPair<double, double>> m_pressureData;
    double m_startTime;
    int m_maxPoints;
    double m_lastTemp;
    double m_lastPress;
    bool m_hasData;

    bool m_inPlaybackMode;
};

#endif
