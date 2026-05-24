#pragma once

#include "ffmpegdecoder.h"

#include <QAudioSink>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QSlider>
#include <QScopedPointer>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void openFile();
    void togglePlayback();
    void stopPlayback();
    void onFrameReady(const QImage &image, qint64 timestampMs);
    void onAudioFormatReady(const QAudioFormat &format);
    void onAudioDataReady(const QByteArray &data);
    void onDurationReady(qint64 durationMs);
    void onPositionChanged(qint64 positionMs);
    void onDecoderError(const QString &message);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void buildUi();
    void connectDecoder();
    void updateVideoPixmap();
    static QString formatTime(qint64 milliseconds);

    FFmpegDecoder *m_decoder = nullptr;
    QLabel *m_videoLabel = nullptr;
    QLabel *m_timeLabel = nullptr;
    QPushButton *m_openButton = nullptr;
    QPushButton *m_playButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QSlider *m_positionSlider = nullptr;

    QImage m_currentFrame;
    qint64 m_durationMs = 0;
    bool m_userSeeking = false;
    bool m_isPlaying = false;

    QScopedPointer<QAudioSink> m_audioSink;
    QIODevice *m_audioDevice = nullptr;
};
