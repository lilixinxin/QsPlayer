#include "ffmpegdecoder.h"

#include <QElapsedTimer>
#include <QMutexLocker>
#include <QtGlobal>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace {

QString ffmpegError(int errorCode)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errorCode, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

qint64 toMilliseconds(int64_t timestamp, AVRational timeBase)
{
    if (timestamp == AV_NOPTS_VALUE) {
        return 0;
    }
    return av_rescale_q(timestamp, timeBase, AVRational {1, 1000});
}

const AVCodec *findDecoder(AVFormatContext *formatContext, AVMediaType type, int *streamIndex)
{
    const int index = av_find_best_stream(formatContext, type, -1, -1, nullptr, 0);
    if (index < 0) {
        *streamIndex = -1;
        return nullptr;
    }

    *streamIndex = index;
    return avcodec_find_decoder(formatContext->streams[index]->codecpar->codec_id);
}

AVCodecContext *openCodecContext(AVFormatContext *formatContext, int streamIndex, const AVCodec *decoder, QString *error)
{
    if (streamIndex < 0 || !decoder) {
        return nullptr;
    }

    AVCodecContext *codecContext = avcodec_alloc_context3(decoder);
    if (!codecContext) {
        *error = "Could not allocate codec context.";
        return nullptr;
    }

    int ret = avcodec_parameters_to_context(codecContext, formatContext->streams[streamIndex]->codecpar);
    if (ret < 0) {
        *error = "Could not copy codec parameters: " + ffmpegError(ret);
        avcodec_free_context(&codecContext);
        return nullptr;
    }

    ret = avcodec_open2(codecContext, decoder, nullptr);
    if (ret < 0) {
        *error = "Could not open codec: " + ffmpegError(ret);
        avcodec_free_context(&codecContext);
        return nullptr;
    }

    return codecContext;
}

} // namespace

FFmpegDecoder::FFmpegDecoder(QObject *parent)
    : QThread(parent)
{
}

FFmpegDecoder::~FFmpegDecoder()
{
    stop();
}

void FFmpegDecoder::open(const QString &filePath)
{
    stop();
    {
        QMutexLocker locker(&m_stateMutex);
        m_filePath = filePath;
        m_stopRequested = false;
        m_paused = true;
        m_seekRequested = false;
        m_seekTargetMs = 0;
    }
    start();
}

void FFmpegDecoder::play()
{
    m_paused = false;
    emit stateChanged(true);
}

void FFmpegDecoder::pause()
{
    m_paused = true;
    emit stateChanged(false);
}

void FFmpegDecoder::stop()
{
    requestStop();
    if (isRunning()) {
        wait();
    }
}

void FFmpegDecoder::seek(qint64 milliseconds)
{
    m_seekTargetMs = milliseconds;
    m_seekRequested = true;
}

void FFmpegDecoder::requestStop()
{
    m_stopRequested = true;
    m_paused = false;
}

void FFmpegDecoder::run()
{
    QString filePath;
    {
        QMutexLocker locker(&m_stateMutex);
        filePath = m_filePath;
    }

    AVFormatContext *formatContext = nullptr;
    int ret = avformat_open_input(&formatContext, filePath.toUtf8().constData(), nullptr, nullptr);
    if (ret < 0) {
        emit errorOccurred("Could not open file: " + ffmpegError(ret));
        return;
    }

    ret = avformat_find_stream_info(formatContext, nullptr);
    if (ret < 0) {
        emit errorOccurred("Could not read stream info: " + ffmpegError(ret));
        avformat_close_input(&formatContext);
        return;
    }

    int videoStream = -1;
    int audioStream = -1;
    QString codecError;
    const AVCodec *videoDecoder = findDecoder(formatContext, AVMEDIA_TYPE_VIDEO, &videoStream);
    const AVCodec *audioDecoder = findDecoder(formatContext, AVMEDIA_TYPE_AUDIO, &audioStream);
    AVCodecContext *videoContext = openCodecContext(formatContext, videoStream, videoDecoder, &codecError);
    if (!codecError.isEmpty()) {
        emit errorOccurred(codecError);
        avformat_close_input(&formatContext);
        return;
    }

    codecError.clear();
    AVCodecContext *audioContext = openCodecContext(formatContext, audioStream, audioDecoder, &codecError);
    if (!codecError.isEmpty()) {
        emit errorOccurred(codecError);
        avcodec_free_context(&videoContext);
        avformat_close_input(&formatContext);
        return;
    }

    if (!videoContext && !audioContext) {
        emit errorOccurred("No playable audio or video stream was found.");
        avformat_close_input(&formatContext);
        return;
    }

    if (formatContext->duration != AV_NOPTS_VALUE) {
        emit durationReady(formatContext->duration / (AV_TIME_BASE / 1000));
    }

    SwsContext *swsContext = nullptr;
    if (videoContext) {
        swsContext = sws_getContext(
            videoContext->width,
            videoContext->height,
            videoContext->pix_fmt,
            videoContext->width,
            videoContext->height,
            AV_PIX_FMT_RGB32,
            SWS_BILINEAR,
            nullptr,
            nullptr,
            nullptr);
    }

    SwrContext *swrContext = nullptr;
    AVChannelLayout outputChannelLayout;
    const int outputChannelCount = audioContext && audioContext->ch_layout.nb_channels > 0
        ? qMin(audioContext->ch_layout.nb_channels, 2)
        : 2;
    av_channel_layout_default(&outputChannelLayout, outputChannelCount);
    const AVSampleFormat outputSampleFormat = AV_SAMPLE_FMT_S16;
    const int outputSampleRate = audioContext ? audioContext->sample_rate : 44100;

    if (audioContext) {
        ret = swr_alloc_set_opts2(
            &swrContext,
            &outputChannelLayout,
            outputSampleFormat,
            outputSampleRate,
            &audioContext->ch_layout,
            audioContext->sample_fmt,
            audioContext->sample_rate,
            0,
            nullptr);
        if (ret < 0 || !swrContext || swr_init(swrContext) < 0) {
            emit errorOccurred("Could not initialize audio resampler.");
            av_channel_layout_uninit(&outputChannelLayout);
            sws_freeContext(swsContext);
            avcodec_free_context(&audioContext);
            avcodec_free_context(&videoContext);
            avformat_close_input(&formatContext);
            return;
        }

        QAudioFormat audioFormat;
        audioFormat.setSampleRate(outputSampleRate);
        audioFormat.setChannelCount(outputChannelLayout.nb_channels);
        audioFormat.setSampleFormat(QAudioFormat::Int16);
        emit audioFormatReady(audioFormat);
    }

    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    AVFrame *rgbFrame = av_frame_alloc();
    QByteArray rgbBuffer;

    if (!packet || !frame || !rgbFrame) {
        emit errorOccurred("Could not allocate FFmpeg packet/frame buffers.");
        av_packet_free(&packet);
        av_frame_free(&frame);
        av_frame_free(&rgbFrame);
        swr_free(&swrContext);
        sws_freeContext(swsContext);
        av_channel_layout_uninit(&outputChannelLayout);
        avcodec_free_context(&audioContext);
        avcodec_free_context(&videoContext);
        avformat_close_input(&formatContext);
        return;
    }

    if (videoContext && rgbFrame) {
        const int rgbBytes = av_image_get_buffer_size(AV_PIX_FMT_RGB32, videoContext->width, videoContext->height, 1);
        rgbBuffer.resize(rgbBytes);
        av_image_fill_arrays(
            rgbFrame->data,
            rgbFrame->linesize,
            reinterpret_cast<const uint8_t *>(rgbBuffer.data()),
            AV_PIX_FMT_RGB32,
            videoContext->width,
            videoContext->height,
            1);
    }

    QElapsedTimer playbackClock;
    playbackClock.start();
    qint64 clockOffsetMs = 0;
    qint64 lastPositionMs = 0;

    auto handleSeek = [&]() {
        if (!m_seekRequested.exchange(false)) {
            return;
        }

        const qint64 seekMs = m_seekTargetMs.load();
        const int64_t seekTarget = seekMs * (AV_TIME_BASE / 1000);
        if (av_seek_frame(formatContext, -1, seekTarget, AVSEEK_FLAG_BACKWARD) >= 0) {
            if (videoContext) {
                avcodec_flush_buffers(videoContext);
            }
            if (audioContext) {
                avcodec_flush_buffers(audioContext);
            }
            clockOffsetMs = seekMs - playbackClock.elapsed();
            lastPositionMs = seekMs;
            emit positionChanged(seekMs);
        }
    };

    auto decodeFrames = [&](AVCodecContext *codecContext, int streamIndex) {
        while (!m_stopRequested) {
            ret = avcodec_receive_frame(codecContext, frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                break;
            }
            if (ret < 0) {
                emit errorOccurred("Could not decode frame: " + ffmpegError(ret));
                m_stopRequested = true;
                break;
            }

            const qint64 timestampMs = toMilliseconds(frame->best_effort_timestamp, formatContext->streams[streamIndex]->time_base);
            lastPositionMs = qMax(lastPositionMs, timestampMs);
            emit positionChanged(lastPositionMs);

            const qint64 targetElapsed = timestampMs - clockOffsetMs;
            while (!m_stopRequested && targetElapsed > playbackClock.elapsed() && !m_seekRequested) {
                msleep(2);
            }
            if (m_seekRequested || m_stopRequested) {
                av_frame_unref(frame);
                handleSeek();
                continue;
            }

            if (streamIndex == videoStream && videoContext && swsContext) {
                sws_scale(
                    swsContext,
                    frame->data,
                    frame->linesize,
                    0,
                    videoContext->height,
                    rgbFrame->data,
                    rgbFrame->linesize);

                QImage image(
                    rgbFrame->data[0],
                    videoContext->width,
                    videoContext->height,
                    rgbFrame->linesize[0],
                    QImage::Format_RGB32);
                emit videoFrameReady(image.copy(), timestampMs);
            } else if (streamIndex == audioStream && audioContext && swrContext) {
                const int maxOutputSamples = av_rescale_rnd(
                    swr_get_delay(swrContext, audioContext->sample_rate) + frame->nb_samples,
                    outputSampleRate,
                    audioContext->sample_rate,
                    AV_ROUND_UP);

                QByteArray audioData;
                audioData.resize(maxOutputSamples * outputChannelLayout.nb_channels * av_get_bytes_per_sample(outputSampleFormat));
                uint8_t *output[] = {reinterpret_cast<uint8_t *>(audioData.data())};
                const int samples = swr_convert(
                    swrContext,
                    output,
                    maxOutputSamples,
                    const_cast<const uint8_t **>(frame->extended_data),
                    frame->nb_samples);

                if (samples > 0) {
                    audioData.resize(samples * outputChannelLayout.nb_channels * av_get_bytes_per_sample(outputSampleFormat));
                    emit audioDataReady(audioData);
                }
            }

            av_frame_unref(frame);
            handleSeek();
        }
    };

    while (!m_stopRequested) {
        while (m_paused && !m_stopRequested) {
            msleep(20);
            clockOffsetMs = lastPositionMs - playbackClock.elapsed();
        }

        handleSeek();
        if (m_stopRequested) {
            break;
        }

        ret = av_read_frame(formatContext, packet);
        if (ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            emit errorOccurred("Could not read packet: " + ffmpegError(ret));
            break;
        }

        if (packet->stream_index == videoStream && videoContext) {
            ret = avcodec_send_packet(videoContext, packet);
            if (ret >= 0) {
                decodeFrames(videoContext, videoStream);
            }
        } else if (packet->stream_index == audioStream && audioContext) {
            ret = avcodec_send_packet(audioContext, packet);
            if (ret >= 0) {
                decodeFrames(audioContext, audioStream);
            }
        }

        av_packet_unref(packet);
    }

    av_packet_free(&packet);
    av_frame_free(&frame);
    av_frame_free(&rgbFrame);
    swr_free(&swrContext);
    sws_freeContext(swsContext);
    av_channel_layout_uninit(&outputChannelLayout);
    avcodec_free_context(&audioContext);
    avcodec_free_context(&videoContext);
    avformat_close_input(&formatContext);

    if (!m_stopRequested) {
        emit finishedPlayback();
    }
    emit stateChanged(false);
}
