#include "mainwindow.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QPixmap>
#include <QResizeEvent>
#include <QStyle>
#include <QTime>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_decoder(new FFmpegDecoder(this))
{
    buildUi();
    connectDecoder();
}

MainWindow::~MainWindow()
{
    m_decoder->stop();
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    m_videoLabel = new QLabel(central);
    m_videoLabel->setAlignment(Qt::AlignCenter);
    m_videoLabel->setMinimumSize(640, 360);
    m_videoLabel->setStyleSheet("QLabel { background: #111; color: #ddd; }");
    m_videoLabel->setText("Open a media file");
    root->addWidget(m_videoLabel, 1);

    m_positionSlider = new QSlider(Qt::Horizontal, central);
    m_positionSlider->setRange(0, 0);
    root->addWidget(m_positionSlider);

    auto *controls = new QHBoxLayout();
    m_openButton = new QPushButton(style()->standardIcon(QStyle::SP_DialogOpenButton), "Open", central);
    m_playButton = new QPushButton(style()->standardIcon(QStyle::SP_MediaPlay), "Play", central);
    m_stopButton = new QPushButton(style()->standardIcon(QStyle::SP_MediaStop), "Stop", central);
    m_timeLabel = new QLabel("00:00 / 00:00", central);
    m_timeLabel->setMinimumWidth(130);

    m_playButton->setEnabled(false);
    m_stopButton->setEnabled(false);

    controls->addWidget(m_openButton);
    controls->addWidget(m_playButton);
    controls->addWidget(m_stopButton);
    controls->addStretch(1);
    controls->addWidget(m_timeLabel);
    root->addLayout(controls);

    setCentralWidget(central);
    setWindowTitle("Qt FFmpeg Player");

    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::openFile);
    connect(m_playButton, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::stopPlayback);

    connect(m_positionSlider, &QSlider::sliderPressed, this, [this]() {
        m_userSeeking = true;
    });
    connect(m_positionSlider, &QSlider::sliderReleased, this, [this]() {
        m_userSeeking = false;
        m_decoder->seek(m_positionSlider->value());
    });
}

void MainWindow::connectDecoder()
{
    connect(m_decoder, &FFmpegDecoder::videoFrameReady, this, &MainWindow::onFrameReady);
    connect(m_decoder, &FFmpegDecoder::audioFormatReady, this, &MainWindow::onAudioFormatReady);
    connect(m_decoder, &FFmpegDecoder::audioDataReady, this, &MainWindow::onAudioDataReady);
    connect(m_decoder, &FFmpegDecoder::durationReady, this, &MainWindow::onDurationReady);
    connect(m_decoder, &FFmpegDecoder::positionChanged, this, &MainWindow::onPositionChanged);
    connect(m_decoder, &FFmpegDecoder::errorOccurred, this, &MainWindow::onDecoderError);
    connect(m_decoder, &FFmpegDecoder::stateChanged, this, [this](bool playing) {
        m_isPlaying = playing;
        m_playButton->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
        m_playButton->setText(playing ? "Pause" : "Play");
    });
    connect(m_decoder, &FFmpegDecoder::finishedPlayback, this, [this]() {
        m_isPlaying = false;
        m_playButton->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
        m_playButton->setText("Play");
        if (m_audioSink) {
            m_audioSink->stop();
            m_audioDevice = nullptr;
        }
    });
}

void MainWindow::openFile()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        "Open media file",
        QString(),
        "Media Files (*.mp4 *.mkv *.avi *.mov *.mp3 *.flac *.wav);;All Files (*.*)");

    if (filePath.isEmpty()) {
        return;
    }

    if (m_audioSink) {
        m_audioSink->stop();
        m_audioSink.reset();
        m_audioDevice = nullptr;
    }

    m_currentFrame = QImage();
    m_durationMs = 0;
    m_timeLabel->setText("00:00 / 00:00");
    m_positionSlider->setRange(0, 0);
    m_videoLabel->setText("Loading...");

    m_decoder->open(filePath);
    m_playButton->setEnabled(true);
    m_stopButton->setEnabled(true);
    m_decoder->play();
}

void MainWindow::togglePlayback()
{
    if (m_isPlaying) {
        m_decoder->pause();
        if (m_audioSink) {
            m_audioSink->suspend();
        }
    } else {
        if (m_audioSink) {
            m_audioSink->resume();
        }
        m_decoder->play();
    }
}

void MainWindow::stopPlayback()
{
    m_decoder->stop();
    if (m_audioSink) {
        m_audioSink->stop();
        m_audioSink.reset();
        m_audioDevice = nullptr;
    }
    m_isPlaying = false;
    m_playButton->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    m_playButton->setText("Play");
    m_playButton->setEnabled(false);
    m_stopButton->setEnabled(false);
    m_positionSlider->setValue(0);
}

void MainWindow::onFrameReady(const QImage &image, qint64)
{
    m_currentFrame = image;
    updateVideoPixmap();
}

void MainWindow::onAudioFormatReady(const QAudioFormat &format)
{
    if (m_audioSink) {
        m_audioSink->stop();
    }

    m_audioSink.reset(new QAudioSink(format, this));
    m_audioSink->setBufferSize(format.bytesForDuration(300000));
    m_audioDevice = m_audioSink->start();
}

void MainWindow::onAudioDataReady(const QByteArray &data)
{
    if (m_audioDevice) {
        m_audioDevice->write(data);
    }
}

void MainWindow::onDurationReady(qint64 durationMs)
{
    m_durationMs = durationMs;
    m_positionSlider->setRange(0, static_cast<int>(durationMs));
    m_timeLabel->setText(QString("%1 / %2").arg(formatTime(0), formatTime(durationMs)));
}

void MainWindow::onPositionChanged(qint64 positionMs)
{
    if (!m_userSeeking) {
        m_positionSlider->setValue(static_cast<int>(positionMs));
    }
    m_timeLabel->setText(QString("%1 / %2").arg(formatTime(positionMs), formatTime(m_durationMs)));
}

void MainWindow::onDecoderError(const QString &message)
{
    QMessageBox::critical(this, "Playback error", message);
    stopPlayback();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updateVideoPixmap();
}

void MainWindow::updateVideoPixmap()
{
    if (m_currentFrame.isNull()) {
        return;
    }

    const QPixmap pixmap = QPixmap::fromImage(m_currentFrame)
        .scaled(m_videoLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_videoLabel->setPixmap(pixmap);
}

QString MainWindow::formatTime(qint64 milliseconds)
{
    const qint64 seconds = milliseconds / 1000;
    const qint64 minutes = seconds / 60;
    const qint64 hours = minutes / 60;

    if (hours > 0) {
        return QString("%1:%2:%3")
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes % 60, 2, 10, QLatin1Char('0'))
            .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }

    return QString("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
}
