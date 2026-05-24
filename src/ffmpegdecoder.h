#pragma once

#include <QAudioFormat>
#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QThread>
#include <QString>
#include <atomic>

class FFmpegDecoder : public QThread
{
    Q_OBJECT

public:
    explicit FFmpegDecoder(QObject *parent = nullptr);
    ~FFmpegDecoder() override;

    void open(const QString &filePath);
    void play();
    void pause();
    void stop();
    void seek(qint64 milliseconds);

signals:
    void videoFrameReady(const QImage &image, qint64 timestampMs);
    void audioFormatReady(const QAudioFormat &format);
    void audioDataReady(const QByteArray &data);
    void durationReady(qint64 durationMs);
    void positionChanged(qint64 positionMs);
    void stateChanged(bool playing);
    void errorOccurred(const QString &message);
    void finishedPlayback();

protected:
    void run() override;

private:
    void requestStop();

    QString m_filePath;
    QMutex m_stateMutex;
    std::atomic_bool m_stopRequested {false};
    std::atomic_bool m_paused {true};
    std::atomic_bool m_seekRequested {false};
    std::atomic<qint64> m_seekTargetMs {0};
};
