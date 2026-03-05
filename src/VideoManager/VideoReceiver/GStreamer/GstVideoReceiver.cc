//-----------------------------------------------------------------------------
// Our pipeline look like this:
//
//              +-->queue-->_decoderValve[-->_decoder-->_videoSink]
//              |
// _source-->_tee
//              |
//              +-->queue-->_recorderValve[-->_fileSink]
//-----------------------------------------------------------------------------

#include "GstVideoReceiver.h"
#include "GStreamerHelpers.h"
#include "QGCLoggingCategory.h"

#include <QtCore/QDateTime>
#include <QtCore/QUrl>
#include <QtQuick/QQuickItem>

#include <gst/gst.h>

QGC_LOGGING_CATEGORY(GstVideoReceiverLog, "Video.GstVideoReceiver")

// Return first udpsrc in bin (by factory name); caller must unref. Used so probe is on real udpsrc for both parsebin and explicit UDP paths.
static GstElement *findUdpsrcInBin(GstBin *bin)
{
    GstElement *udpsrc = nullptr;
    GstIterator *it = gst_bin_iterate_elements(bin);
    GValue val = G_VALUE_INIT;
    while (gst_iterator_next(it, &val) == GST_ITERATOR_OK) {
        GstElement *el = GST_ELEMENT(g_value_get_object(&val));
        GstElementFactory *factory = gst_element_get_factory(el);
        if (factory && strcmp(gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(factory)), "udpsrc") == 0) {
            udpsrc = GST_ELEMENT(gst_object_ref(el));
            g_value_reset(&val);
            gst_iterator_free(it);
            g_value_unset(&val);
            return udpsrc;
        }
        g_value_reset(&val);
    }
    g_value_unset(&val);
    gst_iterator_free(it);
    return udpsrc;
}

GstVideoReceiver::GstVideoReceiver(QObject *parent)
    : VideoReceiver(parent)
    , _worker(new GstVideoWorker(this))
{
    // qCDebug(GstVideoReceiverLog) << this;

    _worker->start();
    (void) connect(&_watchdogTimer, &QTimer::timeout, this, &GstVideoReceiver::_watchdog);
    _watchdogTimer.start(1000);
}

GstVideoReceiver::~GstVideoReceiver()
{
    stop();
    _worker->shutdown();

    // qCDebug(GstVideoReceiverLog) << this;
}

void GstVideoReceiver::start(uint32_t timeout)
{
    if (_needDispatch()) {
        _worker->dispatch([this, timeout]() { start(timeout); });
        return;
    }

    if (_pipeline) {
        qCDebug(GstVideoReceiverLog) << "Already running!" << _uri;
        _dispatchSignal([this]() { emit onStartComplete(STATUS_INVALID_STATE); });
        return;
    }

    if (_uri.isEmpty()) {
        qCDebug(GstVideoReceiverLog) << "Failed because URI is not specified";
        _dispatchSignal([this]() { emit onStartComplete(STATUS_INVALID_URL); });
        return;
    }

    _timeout = timeout;
    _buffer = lowLatency() ? -1 : 0;

    qCDebug(GstVideoReceiverLog) << "Starting" << _uri << ", lowLatency" << lowLatency() << ", timeout" << _timeout;

    _endOfStream = false;

    bool running = false;
    bool pipelineUp = false;

    GstElement *decoderQueue = nullptr;
    GstElement *recorderQueue = nullptr;

    do {
        _tee = gst_element_factory_make("tee", nullptr);
        if (!_tee)  {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('tee') failed";
            break;
        }

        GstPad *pad = gst_element_get_static_pad(_tee, "sink");
        if (!pad) {
            qCCritical(GstVideoReceiverLog) << "gst_element_get_static_pad() failed";
            break;
        }

        _lastSourceFrameTime = 0;
        _streamStartTime = QDateTime::currentSecsSinceEpoch();

        _teeProbeId = gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, _teeProbe, this, nullptr);
        gst_clear_object(&pad);

        decoderQueue = gst_element_factory_make("queue", nullptr);
        if (!decoderQueue)  {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('queue') failed";
            break;
        }
        // In low-latency mode, minimize decoder queueing to keep latency close to a single frame
        if (_buffer < 0) {
            g_object_set(decoderQueue,
                         "max-size-buffers", 1u,
                         "max-size-time", (guint64)0,
                         "max-size-bytes", 0u,
                         "leaky", 2, // GST_QUEUE_LEAK_DOWNSTREAM
                         nullptr);
        }

        _decoderValve = gst_element_factory_make("valve", nullptr);
        if (!_decoderValve)  {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('valve') failed";
            break;
        }

        g_object_set(_decoderValve,
                     "drop", TRUE,
                     nullptr);

        recorderQueue = gst_element_factory_make("queue", nullptr);
        if (!recorderQueue)  {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('queue') failed";
            break;
        }

        _recorderValve = gst_element_factory_make("valve", nullptr);
        if (!_recorderValve) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('valve') failed";
            break;
        }

        g_object_set(_recorderValve,
                     "drop", TRUE,
                     nullptr);

        _pipeline = gst_pipeline_new("receiver");
        if (!_pipeline) {
            qCCritical(GstVideoReceiverLog) << "gst_pipeline_new() failed";
            break;
        }

        g_object_set(_pipeline,
                     "message-forward", TRUE,
                     nullptr);

        _source = _makeSource(_uri);
        if (!_source) {
            qCCritical(GstVideoReceiverLog) << "_makeSource() failed";
            break;
        }

        _sourceQueue = gst_element_factory_make("queue", nullptr);
        if (!_sourceQueue) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('queue') for source failed";
            break;
        }
        // In low-latency mode, minimize source queueing to prevent buffer buildup before tee
        if (_buffer < 0) {
            g_object_set(_sourceQueue,
                         "max-size-buffers", 1u,
                         "max-size-time", (guint64)0,
                         "max-size-bytes", 0u,
                         "leaky", 2, // GST_QUEUE_LEAK_DOWNSTREAM
                         nullptr);
        }

        _decoderCapsFilter = gst_element_factory_make("capsfilter", nullptr);
        if (!_decoderCapsFilter) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('capsfilter') for decoder input failed";
            break;
        }
        GstCaps *decoderInputCaps = gst_caps_from_string("video/x-h264,video/x-h265");
        if (decoderInputCaps) {
            g_object_set(_decoderCapsFilter, "caps", decoderInputCaps, nullptr);
            gst_caps_unref(decoderInputCaps);
        }

        gst_bin_add_many(GST_BIN(_pipeline), _source, _sourceQueue, _tee, decoderQueue, _decoderValve, _decoderCapsFilter, recorderQueue, _recorderValve, nullptr);

        pipelineUp = true;

        GstPad *srcPad = nullptr;
        GstIterator *it = gst_element_iterate_src_pads(_source);
        GValue vpad = G_VALUE_INIT;
        switch (gst_iterator_next(it, &vpad)) {
            case GST_ITERATOR_OK:
                srcPad = GST_PAD(g_value_get_object(&vpad));
                (void) gst_object_ref(srcPad);
                (void) g_value_reset(&vpad);
                break;
            case GST_ITERATOR_RESYNC:
                gst_iterator_resync(it);
                break;
            default:
                break;
        }
        g_value_unset(&vpad);
        gst_iterator_free(it);

        if (srcPad) {
            _onNewSourcePad(srcPad);
            gst_clear_object(&srcPad);
        } else {
            (void) g_signal_connect(_source, "pad-added", G_CALLBACK(_onNewPad), this);
        }

        _udpsrcRecvCount.storeRelaxed(0);
        if (_uri.contains(QStringLiteral("udp://"), Qt::CaseInsensitive) && GST_IS_BIN(_source)) {
            GstElement *udpsrcEl = findUdpsrcInBin(GST_BIN(_source));
            if (udpsrcEl) {
                GstPad *udpPad = gst_element_get_static_pad(udpsrcEl, "src");
                if (udpPad) {
                    _udpsrcProbeId = gst_pad_add_probe(udpPad, GST_PAD_PROBE_TYPE_BUFFER, _udpsrcProbe, this, nullptr);
                    gst_object_unref(udpPad);
                }
                gst_object_unref(udpsrcEl);
            }
        }

        if (!gst_element_link_many(_tee, decoderQueue, _decoderValve, nullptr)) {
            qCCritical(GstVideoReceiverLog) << "Unable to link decoder queue";
            break;
        }

        if (!gst_element_link_many(_tee, recorderQueue, _recorderValve, nullptr)) {
            qCCritical(GstVideoReceiverLog) << "Unable to link recorder queue";
            break;
        }

        GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(_pipeline));
        if (bus) {
            gst_bus_enable_sync_message_emission(bus);
            (void) g_signal_connect(bus, "sync-message", G_CALLBACK(_onBusMessage), this);
            gst_clear_object(&bus);
        }

        GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-initial");
        running = (gst_element_set_state(_pipeline, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE);
    } while(0);

    if (!running) {
        qCCritical(GstVideoReceiverLog) << "Failed";

        if (_pipeline) {
            (void) gst_element_set_state(_pipeline, GST_STATE_NULL);
            gst_clear_object(&_pipeline);
        }

        if (!pipelineUp) {
            gst_clear_object(&_recorderValve);
            gst_clear_object(&recorderQueue);
            gst_clear_object(&_decoderValve);
            gst_clear_object(&_decoderCapsFilter);
            gst_clear_object(&decoderQueue);
            gst_clear_object(&_tee);
            _sourceQueue = nullptr;
            gst_clear_object(&_source);
        }

        // Rate limit restarts on failure. This sleep is OK because we're in the video worker thread.
        QThread::sleep(1);
        _dispatchSignal([this]() { emit onStartComplete(STATUS_FAIL); });
    } else {
        GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-started");
        qCDebug(GstVideoReceiverLog) << "Started" << _uri;

        _dispatchSignal([this]() { emit onStartComplete(STATUS_OK); });
    }
}

void GstVideoReceiver::stop()
{
    if (_needDispatch()) {
        _worker->dispatch([this]() { stop(); });
        return;
    }

    if (_uri.isEmpty()) {
        qCWarning(GstVideoReceiverLog) << "Stop called on empty URI";
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Stopping" << _uri;

    if (_teeProbeId != 0) {
        if (_tee) {
            GstPad *sinkpad = gst_element_get_static_pad(_tee, "sink");
            if (sinkpad) {
                gst_pad_remove_probe(sinkpad, _teeProbeId);
                gst_clear_object(&sinkpad);
            }
        }
        _teeProbeId = 0;
    }
    if (_udpsrcProbeId != 0 && _source && GST_IS_BIN(_source)) {
        GstElement *udpsrcEl = findUdpsrcInBin(GST_BIN(_source));
        if (udpsrcEl) {
            GstPad *udpPad = gst_element_get_static_pad(udpsrcEl, "src");
            if (udpPad) {
                gst_pad_remove_probe(udpPad, _udpsrcProbeId);
                gst_object_unref(udpPad);
            }
            gst_object_unref(udpsrcEl);
        }
        _udpsrcProbeId = 0;
    }

    if (_pipeline) {
        GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(_pipeline));
        if (bus) {
            gst_bus_disable_sync_message_emission(bus);
            (void) g_signal_handlers_disconnect_by_data(bus, this);

            gboolean recordingValveClosed = TRUE;
            g_object_get(_recorderValve, "drop", &recordingValveClosed, nullptr);

            if (!recordingValveClosed) {
                (void) gst_element_send_event(_pipeline, gst_event_new_eos());

                GstMessage *msg = gst_bus_timed_pop_filtered(bus, GST_CLOCK_TIME_NONE, (GstMessageType)(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
                if (msg) {
                    switch (GST_MESSAGE_TYPE(msg)) {
                    case GST_MESSAGE_EOS:
                        qCDebug(GstVideoReceiverLog) << "End of stream received!";
                        break;
                    case GST_MESSAGE_ERROR:
                        qCCritical(GstVideoReceiverLog) << "Error stopping pipeline!";
                        break;
                    default:
                        break;
                    }

                    gst_clear_message(&msg);
                } else {
                    qCCritical(GstVideoReceiverLog) << "gst_bus_timed_pop_filtered() failed";
                }
            }

            gst_clear_object(&bus);
        } else {
            qCCritical(GstVideoReceiverLog) << "gst_pipeline_get_bus() failed";
        }

        (void) gst_element_set_state(_pipeline, GST_STATE_NULL);

        // FIXME: check if branch is connected and remove all elements from branch
        if (_fileSink) {
           _shutdownRecordingBranch();
        }

        if (_videoSink) {
            _shutdownDecodingBranch(true /*pipelineAlreadyNull*/);
        }

        GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-stopped");

        gst_clear_object(&_pipeline);
        _pipeline = nullptr;

        _recorderValve = nullptr;
        _decoderValve = nullptr;
        _decoderCapsFilter = nullptr;
        _tee = nullptr;
        _sourceQueue = nullptr;
        _source = nullptr;

        _lastSourceFrameTime = 0;
        _streamStartTime = 0;

        if (_streaming) {
            _streaming = false;
            qCDebug(GstVideoReceiverLog) << "Streaming stopped" << _uri;
            _dispatchSignal([this]() { emit streamingChanged(_streaming); });
        } else {
            qCDebug(GstVideoReceiverLog) << "Streaming did not start" << _uri;
        }
    }

    qCDebug(GstVideoReceiverLog) << "Stopped" << _uri;

    _dispatchSignal([this]() { emit onStopComplete(STATUS_OK); });
}

void GstVideoReceiver::startDecoding(void *sink)
{
    if (!sink) {
        qCCritical(GstVideoReceiverLog) << "VideoSink is NULL" << _uri;
        return;
    }

    if (_needDispatch()) {
        _worker->dispatch([this, sink]() mutable { startDecoding(sink); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Starting decoding" << _uri;

    if (!_widget) {
        qCDebug(GstVideoReceiverLog) << "Video Widget is NULL" << _uri;
        _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_FAIL); });
        return;
    }

    if (!_pipeline) {
        gst_clear_object(&_videoSink);
    }

    if (_videoSink || _decoding) {
        qCDebug(GstVideoReceiverLog) << "Already decoding!" << _uri;
        _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_INVALID_STATE); });
        return;
    }

    GstElement *videoSink = GST_ELEMENT(sink);
    GstPad *pad = gst_element_get_static_pad(videoSink, "sink");
    if (!pad) {
        qCCritical(GstVideoReceiverLog) << "Unable to find sink pad of video sink" << _uri;
        _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_FAIL); });
        return;
    }

    _lastVideoFrameTime = 0;
    _resetVideoSink = true;

    _videoSinkProbeId = gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, _videoSinkProbe, this, nullptr);
    gst_clear_object(&pad);

    _videoSink = videoSink;
    gst_object_ref(_videoSink);

    _removingDecoder = false;

    // IMPORTANT: Set valve drop=FALSE BEFORE adding decoder, otherwise decodebin3 receives no data
    g_object_set(_decoderValve,
                 "drop", FALSE,
                 nullptr);

    if (!_streaming) {
        _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_OK); });
        return;
    }

    if (!_addDecoder(_decoderValve)) {
        qCCritical(GstVideoReceiverLog) << "_addDecoder() failed" << _uri;
        _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_FAIL); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Decoding started" << _uri;

    _dispatchSignal([this]() { emit onStartDecodingComplete(STATUS_OK); });
}

void GstVideoReceiver::stopDecoding()
{
    if (_needDispatch()) {
        _worker->dispatch([this]() { stopDecoding(); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Stopping decoding" << _uri;

    if (!_pipeline || !_decoding) {
        qCDebug(GstVideoReceiverLog) << "Not decoding!" << _uri;
        _dispatchSignal([this]() { emit onStopDecodingComplete(STATUS_INVALID_STATE); });
        return;
    }

    g_object_set(_decoderValve,
                 "drop", TRUE,
                 nullptr);

    _removingDecoder = true;

    const bool ret = _unlinkBranch(_decoderValve);

    // FIXME: it is much better to emit onStopDecodingComplete() after decoding is really stopped
    // (which happens later due to async design) but as for now it is also not so bad...
    _dispatchSignal([this, ret](){ emit onStopDecodingComplete(ret ? STATUS_OK : STATUS_FAIL); });
}

void GstVideoReceiver::startRecording(const QString &videoFile, FILE_FORMAT format)
{
    if (_needDispatch()) {
        const QString cachedVideoFile = videoFile;
        _worker->dispatch([this, cachedVideoFile, format]() { startRecording(cachedVideoFile, format); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Starting recording" << _uri;

    if (!_pipeline) {
        qCDebug(GstVideoReceiverLog) << "Streaming is not active!" << _uri;
        _dispatchSignal([this](){ emit onStartRecordingComplete(STATUS_INVALID_STATE); });
        return;
    }

    if (_recording) {
        qCDebug(GstVideoReceiverLog) << "Already recording!" << _uri;
        _dispatchSignal([this]() { emit onStartRecordingComplete(STATUS_INVALID_STATE); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "New video file:" << videoFile << _uri;

    _fileSink = _makeFileSink(videoFile, format);
    if (!_fileSink) {
        qCCritical(GstVideoReceiverLog) << "_makeFileSink() failed" << _uri;
        _dispatchSignal([this]() { emit onStartRecordingComplete(STATUS_FAIL); });
        return;
    }

    _removingRecorder = false;

    (void) gst_object_ref(_fileSink);

    gst_bin_add(GST_BIN(_pipeline), _fileSink);

    if (!gst_element_link(_recorderValve, _fileSink)) {
        qCCritical(GstVideoReceiverLog) << "Failed to link valve and file sink" << _uri;
        _dispatchSignal([this]() { emit onStartRecordingComplete(STATUS_FAIL); });
        return;
    }

    (void) gst_element_sync_state_with_parent(_fileSink);

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-with-filesink");

    // Install a probe on the recording branch to drop buffers until we hit our first keyframe
    // When we hit our first keyframe, we can offset the timestamps appropriately according to the first keyframe time
    // This will ensure the first frame is a keyframe at t=0, and decoding can begin immediately on playback
    GstPad *probepad = gst_element_get_static_pad(_recorderValve, "src");
    if (!probepad) {
        qCCritical(GstVideoReceiverLog) << "gst_element_get_static_pad() failed" << _uri;
        _dispatchSignal([this]() { emit onStartRecordingComplete(STATUS_FAIL); });
        return;
    }

    (void) gst_pad_add_probe(probepad, GST_PAD_PROBE_TYPE_BUFFER, _keyframeWatch, this, nullptr); // to drop the buffers until key frame is received
    gst_clear_object(&probepad);

    g_object_set(_recorderValve,
                 "drop", FALSE,
                 nullptr);

    _recordingOutput = videoFile;
    _recording = true;
    qCDebug(GstVideoReceiverLog) << "Recording started" << _uri;
    _dispatchSignal([this]() {
        emit onStartRecordingComplete(STATUS_OK);
        emit recordingChanged(_recording);
    });
}

void GstVideoReceiver::stopRecording()
{
    if (_needDispatch()) {
        _worker->dispatch([this]() { stopRecording(); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Stopping recording" << _uri;

    if (!_pipeline || !_recording) {
        qCDebug(GstVideoReceiverLog) << "Not recording!" << _uri;
        _dispatchSignal([this]() { emit onStopRecordingComplete(STATUS_INVALID_STATE); });
        return;
    }

    g_object_set(_recorderValve,
                 "drop", TRUE,
                 nullptr);

    _removingRecorder = true;

    const bool ret = _unlinkBranch(_recorderValve);

    // FIXME: it is much better to emit onStopRecordingComplete() after recording is really stopped
    // (which happens later due to async design) but as for now it is also not so bad...
    _dispatchSignal([this, ret]() { emit onStopRecordingComplete(ret ? STATUS_OK : STATUS_FAIL); });
}

void GstVideoReceiver::takeScreenshot(const QString &imageFile)
{
    if (_needDispatch()) {
        const QString cachedImageFile = imageFile;
        _worker->dispatch([this, cachedImageFile]() { takeScreenshot(cachedImageFile); });
        return;
    }

    qCDebug(GstVideoReceiverLog) << "taking screenshot" << _uri;

    // FIXME: record screenshot here
    _dispatchSignal([this]() { emit onTakeScreenshotComplete(STATUS_NOT_IMPLEMENTED); });
}

void GstVideoReceiver::_watchdog()
{
    _worker->dispatch([this]() {
        if (!_pipeline) {
            return;
        }

        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (_lastSourceFrameTime == 0) {
            _lastSourceFrameTime = now;
        }

        if (_uri.contains(QStringLiteral("udp://"), Qt::CaseInsensitive) && _streamStartTime > 0) {
            const qint64 age = now - _streamStartTime;
            if (age == 5 || age == 10 || age == 15 || age == 20) {
                const quint64 recv = _udpsrcRecvCount.loadRelaxed();
                qCDebug(GstVideoReceiverLog) << "udpsrc received" << recv << "buffers in" << age << "s" << _uri;
            }
        }

        // First 10s after start use 10s timeout so user can start ffmpeg after QGC
        const uint32_t sourceTimeout = (_streamStartTime && (now - _streamStartTime) < 10) ? 10u : _timeout;
        qint64 elapsed = now - _lastSourceFrameTime;
        if (elapsed > static_cast<qint64>(sourceTimeout)) {
            const quint64 recv = _udpsrcRecvCount.loadRelaxed();
            qCDebug(GstVideoReceiverLog) << "Stream timeout, no frames for" << elapsed << _uri << ", udpsrc received" << recv << "buffers";
            _dispatchSignal([this]() { emit timeout(); });
            stop();
        }

        if (_decoding && !_removingDecoder) {
            if (_lastVideoFrameTime == 0) {
                _lastVideoFrameTime = now;
            }

            elapsed = now - _lastVideoFrameTime;
            if (elapsed > (_timeout * 2)) {
                qCDebug(GstVideoReceiverLog) << "Video decoder timeout, no frames for" << elapsed << _uri;
                _dispatchSignal([this]() { emit timeout(); });
                stop();
            }
        }
    });
}

void GstVideoReceiver::_handleEOS()
{
    if (!_pipeline) {
        return;
    }

    if (_endOfStream) {
        stop();
    } else if (_decoding && _removingDecoder) {
        _shutdownDecodingBranch();
    } else if (_recording && _removingRecorder) {
        _shutdownRecordingBranch();
    } /*else {
        qCWarning(GstVideoReceiverLog) << "Unexpected EOS!";
        stop();
    }*/
}

void GstVideoReceiver::_onParserDeepElementAdded(GstBin *bin, GstBin *sub_bin, GstElement *element, gpointer data)
{
    Q_UNUSED(bin); Q_UNUSED(sub_bin); Q_UNUSED(data)

    GstElementFactory *factory = gst_element_get_factory(element);
    if (factory) {
        const gchar *name = gst_plugin_feature_get_name(GST_PLUGIN_FEATURE(factory));
        if (strcmp(name, "rtpjitterbuffer") == 0) {
            g_object_set(element, "latency", 0u, nullptr);
            qCDebug(GstVideoReceiverLog) << "_onParserDeepElementAdded: set rtpjitterbuffer latency=0 for low-latency mode";
        }
    }
}

gboolean GstVideoReceiver::_filterParserCaps(GstElement *bin, GstPad *pad, GstElement *element, GstQuery *query, gpointer data)
{
    Q_UNUSED(bin); Q_UNUSED(pad); Q_UNUSED(element); Q_UNUSED(data)

    if (GST_QUERY_TYPE(query) != GST_QUERY_CAPS) {
        return FALSE;
    }

    GstCaps *srcCaps;
    gst_query_parse_caps(query, &srcCaps);
    if (!srcCaps || gst_caps_is_any(srcCaps)) {
        return FALSE;
    }

    GstCaps *sinkCaps = nullptr;
    GstCaps *filter = nullptr;
    GstStructure *structure = gst_caps_get_structure(srcCaps, 0);
    const gchar *capsName = gst_structure_get_name(structure);

    qCDebug(GstVideoReceiverLog) << "_filterParserCaps: received caps:" << capsName;

    if (gst_structure_has_name(structure, "application/x-rtp")) {
        // For RTP streams, force parsebin to use H264/H265 depayloader
        // This is critical for UDP H.264 streams - without this, parsebin passes RTP packets through
        filter = gst_caps_from_string("application/x-rtp");
        if (gst_caps_can_intersect(srcCaps, filter)) {
            // Check if it's H264 or H265 based on encoding-name or media
            const gchar *media = gst_structure_get_string(structure, "media");
            const gchar *encodingName = gst_structure_get_string(structure, "encoding-name");

            if (media && strcmp(media, "video") == 0) {
                if (encodingName && (strcmp(encodingName, "H264") == 0 || strcmp(encodingName, "H265") == 0)) {
                    // Force video/x-h264 or video/x-h265 output
                    if (encodingName && strcmp(encodingName, "H265") == 0) {
                        sinkCaps = gst_caps_from_string("video/x-h265");
                    } else {
                        sinkCaps = gst_caps_from_string("video/x-h264");
                    }
                    qCDebug(GstVideoReceiverLog) << "_filterParserCaps: forcing H264/H265 for RTP stream";
                }
            }
        }
        gst_clear_caps(&filter);
    } else if (gst_structure_has_name(structure, "video/x-h265")) {
        filter = gst_caps_from_string("video/x-h265");
        if (gst_caps_can_intersect(srcCaps, filter)) {
            sinkCaps = gst_caps_from_string("video/x-h265,stream-format=hvc1");
        }
        gst_clear_caps(&filter);
    } else if (gst_structure_has_name(structure, "video/x-h264")) {
        filter = gst_caps_from_string("video/x-h264");
        if (gst_caps_can_intersect(srcCaps, filter)) {
            // Use byte-stream format for UDP RTP H.264 (RTP depayloader outputs byte-stream, not avc)
            sinkCaps = gst_caps_from_string("video/x-h264");
        }
        gst_clear_caps(&filter);
    }

    if (sinkCaps) {
        gst_query_set_caps_result(query, sinkCaps);
        gst_clear_caps(&sinkCaps);
        return TRUE;
    }

    return FALSE;
}

GstElement *GstVideoReceiver::_makeSource(const QString &input)
{
    if (input.isEmpty()) {
        qCCritical(GstVideoReceiverLog) << "Failed because URI is not specified";
        return nullptr;
    }

    const QUrl sourceUrl(input);

    const bool isRtsp = sourceUrl.scheme().startsWith("rtsp", Qt::CaseInsensitive);
    const bool isUdp264 = input.contains("udp://", Qt::CaseInsensitive);
    const bool isUdp265 = input.contains("udp265://", Qt::CaseInsensitive);
    const bool isUdpMPEGTS = input.contains("mpegts://", Qt::CaseInsensitive);
    const bool isTcpMPEGTS = input.contains("tcp://", Qt::CaseInsensitive);

    GstElement *source = nullptr;
    GstElement *buffer = nullptr;
    GstElement *tsdemux = nullptr;
    GstElement *parser = nullptr;
    GstElement *bin = nullptr;
    GstElement *srcbin = nullptr;

    do {
        if (isRtsp) {
            if (!GStreamer::is_valid_rtsp_uri(input.toUtf8().constData())) {
                qCCritical(GstVideoReceiverLog) << "Invalid RTSP URI:" << input;
                break;
            }

            source = gst_element_factory_make("rtspsrc", "source");
            if (!source) {
                qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('rtspsrc') failed";
                break;
            }

            // In low-latency mode use 0ms RTSP buffering to target <100ms end-to-end
            const int rtspLatencyMs = (_buffer < 0) ? 0 : 25;
            g_object_set(source,
                         "location", input.toUtf8().constData(),
                         "latency", rtspLatencyMs,
                         nullptr);
        } else if (isTcpMPEGTS) {
            source = gst_element_factory_make("tcpclientsrc", "source");
            if (!source) {
                qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('tcpclientsrc') failed";
                break;
            }

            const QString host = sourceUrl.host();
            const quint16 port = sourceUrl.port();
            g_object_set(source,
                         "host", host.toUtf8().constData(),
                         "port", port,
                         nullptr);
        } else if (isUdp264 || isUdp265 || isUdpMPEGTS) {
            source = gst_element_factory_make("udpsrc", "source");
            if (!source) {
                qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('udpsrc') failed";
                break;
            }

            const QString uri = QStringLiteral("udp://%1:%2").arg(sourceUrl.host(), QString::number(sourceUrl.port()));
            g_object_set(source,
                         "uri", uri.toUtf8().constData(),
                         nullptr);

            // Use RTP caps matching official QGC code before e3907f4
            // FFmpeg sends H264 RTP with dynamic payload - need encoding-name for proper negotiation
            GstCaps *caps = nullptr;
            if (isUdp264) {
                caps = gst_caps_from_string("application/x-rtp, media=(string)video, clock-rate=(int)90000, encoding-name=(string)H264");
                if (!caps) {
                    qCCritical(GstVideoReceiverLog) << "gst_caps_from_string() failed";
                    break;
                }
            } else if (isUdp265) {
                caps = gst_caps_from_string("application/x-rtp, media=(string)video, clock-rate=(int)90000, encoding-name=(string)H265");
                if (!caps) {
                    qCCritical(GstVideoReceiverLog) << "gst_caps_from_string() failed";
                    break;
                }
            }

            if (caps) {
                g_object_set(source,
                             "caps", caps,
                             nullptr);
                gst_clear_caps(&caps);
            }
        } else {
            qCDebug(GstVideoReceiverLog) << "URI is not recognized";
        }

        if (!source) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make() for data source failed";
            break;
        }

        bin = gst_bin_new("sourcebin");
        if (!bin) {
            qCCritical(GstVideoReceiverLog) << "gst_bin_new('sourcebin') failed";
            break;
        }

        // UDP: parsebin + sourceQueue (receives; explicit depay path gets 0 buffers on Windows).
        parser = gst_element_factory_make("parsebin", "parser");
        if (!parser) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('parsebin') failed";
            break;
        }

        (void) g_signal_connect(parser, "autoplug-query", G_CALLBACK(_filterParserCaps), nullptr);

        // In low-latency mode, intercept elements added inside parsebin to set rtpjitterbuffer latency=0
        if (_buffer < 0) {
            (void) g_signal_connect(parser, "deep-element-added", G_CALLBACK(_onParserDeepElementAdded), nullptr);
        }

        gst_bin_add_many(GST_BIN(bin), source, parser, nullptr);

        // FIXME: AV: Android does not determine MPEG2-TS via parsebin - have to explicitly state which demux to use
        // FIXME: AV: tsdemux handling is a bit ugly - let's try to find elegant solution for that later
        if (isTcpMPEGTS || isUdpMPEGTS) {
            tsdemux = gst_element_factory_make("tsdemux", nullptr);
            if (!tsdemux) {
                qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('tsdemux') failed";
                break;
            }

            (void) gst_bin_add(GST_BIN(bin), tsdemux);

            if (!gst_element_link(source, tsdemux)) {
                qCCritical(GstVideoReceiverLog) << "gst_element_link() failed";
                break;
            }

            source = tsdemux;
            tsdemux = nullptr;
        }

        int probeRes = 0;
        (void) gst_element_foreach_src_pad(source, _padProbe, &probeRes);

        if (probeRes & 1) {
            if ((probeRes & 2) && (_buffer >= 0)) {
                buffer = gst_element_factory_make("rtpjitterbuffer", nullptr);
                if (!buffer) {
                    qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('rtpjitterbuffer') failed";
                    break;
                }

                (void) gst_bin_add(GST_BIN(bin), buffer);

                if (!gst_element_link_many(source, buffer, parser, nullptr)) {
                    qCCritical(GstVideoReceiverLog) << "gst_element_link() failed";
                    break;
                }
            } else {
                if (!gst_element_link(source, parser)) {
                    qCCritical(GstVideoReceiverLog) << "gst_element_link() failed";
                    break;
                }
            }
        } else {
            (void) g_signal_connect(source, "pad-added", G_CALLBACK(_linkPad), parser);
        }

        (void) g_signal_connect(parser, "pad-added", G_CALLBACK(_wrapWithGhostPad), nullptr);

        source = tsdemux = buffer = parser = nullptr;

        srcbin = bin;
        bin = nullptr;
    } while(0);

    gst_clear_object(&bin);
    gst_clear_object(&parser);
    gst_clear_object(&tsdemux);
    gst_clear_object(&buffer);
    gst_clear_object(&source);

    return srcbin;
}

GstElement *GstVideoReceiver::_makeDecoder(GstCaps *caps, GstElement *videoSink)
{
    Q_UNUSED(caps); Q_UNUSED(videoSink)

    GstElement *decoder = gst_element_factory_make("decodebin3", nullptr);
    if (!decoder) {
        qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('decodebin3') failed";
    }

    return decoder;
}

GstElement *GstVideoReceiver::_makeFileSink(const QString &videoFile, FILE_FORMAT format)
{
    GstElement *fileSink = nullptr;
    GstElement *mux = nullptr;
    GstElement *sink = nullptr;
    GstElement *bin = nullptr;
    bool releaseElements = true;

    do {
        if (!isValidFileFormat(format)) {
            qCCritical(GstVideoReceiverLog) << "Unsupported file format";
            break;
        }

        mux = gst_element_factory_make(_kFileMux[format], nullptr);
        if (!mux) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('" << _kFileMux[format] << "') failed";
            break;
        }

        sink = gst_element_factory_make("filesink", nullptr);
        if (!sink) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('filesink') failed";
            break;
        }

        g_object_set(sink,
                     "location", qPrintable(videoFile),
                     nullptr);

        bin = gst_bin_new("sinkbin");
        if (!bin) {
            qCCritical(GstVideoReceiverLog) << "gst_bin_new('sinkbin') failed";
            break;
        }

        GstPadTemplate *padTemplate = gst_element_class_get_pad_template(GST_ELEMENT_GET_CLASS(mux), "video_%u");
        if (!padTemplate) {
            qCCritical(GstVideoReceiverLog) << "gst_element_class_get_pad_template(mux) failed";
            break;
        }

        // FIXME: pad handling is potentially leaking (and other similar places too!)
        GstPad *pad = gst_element_request_pad(mux, padTemplate, nullptr, nullptr);
        if (!pad) {
            qCCritical(GstVideoReceiverLog) << "gst_element_request_pad(mux) failed";
            break;
        }

        gst_bin_add_many(GST_BIN(bin), mux, sink, nullptr);

        releaseElements = false;

        GstPad *ghostpad = gst_ghost_pad_new("sink", pad);
        (void) gst_element_add_pad(bin, ghostpad);
        gst_clear_object(&pad);

        if (!gst_element_link(mux, sink)) {
            qCCritical(GstVideoReceiverLog) << "gst_element_link() failed";
            break;
        }

        fileSink = bin;
        bin = nullptr;
    } while(0);

    if (releaseElements) {
        gst_clear_object(&sink);
        gst_clear_object(&mux);
    }

    gst_clear_object(&bin);
    return fileSink;
}

void GstVideoReceiver::_onNewSourcePad(GstPad *pad)
{
    // FIXME: check for caps - if this is not video stream (and preferably - one of these which we have to support) then simply skip it
    GstPad *queueSink = _sourceQueue ? gst_element_get_static_pad(_sourceQueue, "sink") : nullptr;
    if (!queueSink || gst_pad_link(pad, queueSink) != GST_PAD_LINK_OK) {
        qCCritical(GstVideoReceiverLog) << "Unable to link source to queue";
        gst_clear_object(&queueSink);
        return;
    }
    gst_object_unref(queueSink);
    if (!gst_element_link(_sourceQueue, _tee)) {
        qCCritical(GstVideoReceiverLog) << "Unable to link source queue to tee";
        return;
    }

    if (!_streaming) {
        _streaming = true;
        qCDebug(GstVideoReceiverLog) << "Streaming started" << _uri;
        _dispatchSignal([this]() { emit streamingChanged(_streaming); });
    }

    (void) gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM, _eosProbe, this, nullptr);
    if (!_videoSink) {
        return;
    }

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-with-new-source-pad");

    // IMPORTANT: Set valve drop=FALSE BEFORE adding decoder, otherwise decodebin3 receives no data
    g_object_set(_decoderValve,
                 "drop", FALSE,
                 nullptr);

    if (!_addDecoder(_decoderValve)) {
        qCCritical(GstVideoReceiverLog) << "_addDecoder() failed";
        return;
    }

    qCDebug(GstVideoReceiverLog) << "Decoding started" << _uri;
}

void GstVideoReceiver::_logDecodebin3SelectedCodec(GstElement *decodebin3)
{
    GValue value = G_VALUE_INIT;
    GstIterator *iter = gst_bin_iterate_elements(GST_BIN(decodebin3));
    GstElement *child;

    while (gst_iterator_next(iter, &value) == GST_ITERATOR_OK) {
        child = GST_ELEMENT(g_value_get_object(&value));
        GstElementFactory *factory = gst_element_get_factory(child);

        if (factory) {
            gboolean is_decoder = gst_element_factory_list_is_type(factory, GST_ELEMENT_FACTORY_TYPE_DECODER);
            if (is_decoder) {
                const gchar *decoderKlass = gst_element_factory_get_klass(factory);
                GstPluginFeature *feature = GST_PLUGIN_FEATURE(factory);
                const gchar *featureName = gst_plugin_feature_get_name(feature);
                const guint rank = gst_plugin_feature_get_rank(feature);
                bool isHardwareDecoder = GStreamer::is_hardware_decoder_factory(factory);

                QString pluginName = featureName;
                GstPlugin *plugin = gst_plugin_feature_get_plugin(feature);
                if (plugin) {
                    pluginName = gst_plugin_get_name(plugin);
                    gst_object_unref(plugin);
                }
                qCDebug(GstVideoReceiverLog) << "Decodebin3 selected codec:rank -" << pluginName << "/" << featureName << "-" << decoderKlass << (isHardwareDecoder ? "(HW)" : "(SW)") << ":" << rank;
            }
        }
        g_value_reset(&value);
    }
    g_value_unset(&value);
    gst_iterator_free(iter);
}


void GstVideoReceiver::_onNewDecoderPad(GstPad *pad)
{
    qCDebug(GstVideoReceiverLog) << "_onNewDecoderPad" << _uri;

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-with-new-decoder-pad");

    if (GST_IS_BIN(_decoder)) {
        _logDecodebin3SelectedCodec(_decoder);
    }

    if (!_addVideoSink(pad)) {
        qCCritical(GstVideoReceiverLog) << "_addVideoSink() failed";
    }
}

bool GstVideoReceiver::_addDecoderUdpRtpH264(GstElement *src)
{
    // NOTE: parsebin in sourcebin already handles RTP depayloading (rtph264depay) upstream.
    // By the time data reaches _decoderValve, it is already video/x-h264 (byte-stream).
    // Use h264parse + decodebin3 so that the decoder selection (HW/SW) is governed by
    // the GStreamer rank priorities set via ForceVideoDecoder settings.

    GstElement *h264parse = gst_element_factory_make("h264parse", nullptr);
    if (!h264parse) {
        qCCritical(GstVideoReceiverLog) << "UDP RTP H264: gst_element_factory_make('h264parse') failed";
        return false;
    }
    // emit SPS/PPS before each IDR so the downstream decoder can always resync
    g_object_set(h264parse,
                 "config-interval", -1,
                 nullptr);

    // Select decoder: try hardware decoders by priority, fall back to decodebin3 (which uses avdec_h264).
    //
    // WHY NOT decodebin3 for hardware selection:
    //   decodebin3 makes its decoder selection at pipeline startup time based on h264parse's static pad
    //   template caps (stream-format + alignment only, NO profile). Hardware decoders like d3d11h264dec
    //   require profile in the caps. decodebin3 cannot select them at link time.
    //
    // WHY capsfilter between h264parse and hardware decoder:
    //   gst_element_link does a static pad template intersection at link time (before any data flows).
    //   h264parse src template: video/x-h264, stream-format={avc,avc3,byte-stream}, alignment={au,nal}
    //   d3d11h264dec sink template: video/x-h264, stream-format={avc,avc3,byte-stream}, alignment=au,
    //                               profile={high,main,constrained-baseline,baseline,...}
    //   Because h264parse template has no profile field but d3d11h264dec requires one of a fixed set,
    //   the intersection is empty → link is marked as negotiation-failed → not-negotiated at startup.
    //   Solution: insert an explicit capsfilter with profile=high,alignment=au,stream-format=byte-stream
    //   to bridge the two templates. The capsfilter satisfies d3d11h264dec's requirement at link time.
    //   When h264parse parses the first SPS it emits updated caps with the real profile/width/height;
    //   if the actual profile differs from "high", d3d11h264dec will re-negotiate automatically.
    //
    // WHY buffer-probe for src pad connection:
    //   d3d11h264dec has a static (Always) src pad whose caps are ANY until the first frame is decoded.
    //   _addVideoSink() must be called only after caps are concrete, or not-negotiated occurs downstream.
    //   A one-shot GST_PAD_PROBE_TYPE_BUFFER probe fires only after the first decoded output buffer,
    //   guaranteeing the src pad caps are fully resolved at that point.

    // Try hardware decoders in priority order.
    // After creating each element, attempt to transition it to GST_STATE_READY.
    // Some hardware decoders (e.g. d3d11h264dec) can be created successfully by the factory but
    // fail to initialise at READY state (missing DirectX device, driver issues, etc.).
    // If state change fails, discard that element and try the next one.
    static const char* const kHwDecoders[] = {"d3d11h264dec", "nvh264dec", "qsvh264dec", nullptr};
    GstElement *decoder = nullptr;
    const char *chosenDecoder = nullptr;
    for (int i = 0; kHwDecoders[i] != nullptr; ++i) {
        GstElement *candidate = gst_element_factory_make(kHwDecoders[i], nullptr);
        if (!candidate) {
            continue;
        }
        // Probe: try to bring the element to READY state in isolation (no bin)
        GstStateChangeReturn ret = gst_element_set_state(candidate, GST_STATE_READY);
        if (ret == GST_STATE_CHANGE_FAILURE) {
            qCDebug(GstVideoReceiverLog) << "UDP RTP H264: hardware decoder" << kHwDecoders[i]
                                         << "failed to reach READY state, skipping";
            gst_element_set_state(candidate, GST_STATE_NULL);
            gst_object_unref(candidate);
            continue;
        }
        // Bring back to NULL before adding to pipeline
        gst_element_set_state(candidate, GST_STATE_NULL);
        decoder = candidate;
        chosenDecoder = kHwDecoders[i];
        qCDebug(GstVideoReceiverLog) << "UDP RTP H264: using hardware decoder:" << chosenDecoder;
        break;
    }
    // Fall back to decodebin3 (uses avdec_h264 as SW fallback)
    if (!decoder) {
        decoder = gst_element_factory_make("decodebin3", nullptr);
        chosenDecoder = "decodebin3";
        qCDebug(GstVideoReceiverLog) << "UDP RTP H264: no hardware decoder available, falling back to decodebin3";
    }
    if (!decoder) {
        qCCritical(GstVideoReceiverLog) << "UDP RTP H264: all decoder factory_make calls failed";
        gst_clear_object(&h264parse);
        return false;
    }

    const bool isDecodebin3 = (g_strcmp0(chosenDecoder, "decodebin3") == 0);

    // Remove invalid property set (GstH264Parse in GStreamer 1.24 has no 'output-format' property).
    // h264parse output format is determined entirely by downstream caps negotiation.

    if (isDecodebin3) {
        // ── decodebin3 path ──────────────────────────────────────────────────────────────────────
        // decodebin3 handles all negotiation internally and exposes its src pad via pad-added signal.
        gst_bin_add_many(GST_BIN(_pipeline), h264parse, decoder, nullptr);
        (void) gst_element_sync_state_with_parent(h264parse);
        (void) gst_element_sync_state_with_parent(decoder);

        if (!gst_element_link(src, h264parse) || !gst_element_link(h264parse, decoder)) {
            qCCritical(GstVideoReceiverLog) << "UDP RTP H264: unable to link chain for decodebin3";
            return false;
        }
        _decoder = decoder;
        (void) gst_object_ref(_decoder);
        (void) g_signal_connect(_decoder, "pad-added", G_CALLBACK(_onNewPad), this);
        qCDebug(GstVideoReceiverLog) << "UDP RTP H264 chain linked (h264parse+decodebin3), waiting for pad-added" << _uri;

    } else {
        // ── Hardware decoder path ─────────────────────────────────────────────────────────────────
        //
        // WHY deferred connection via h264parse src BUFFER probe:
        //   d3d11h264dec (and other HW decoders) base class GstH264Decoder calls
        //   gst_video_decoder_negotiate() during its NULL→PAUSED→PLAYING state change.
        //   This function performs upstream caps negotiation requiring a complete set of caps:
        //     profile, width, height (in addition to stream-format and alignment).
        //   h264parse only learns these values after parsing the first SPS NAL unit from the
        //   bitstream. Before receiving any data, h264parse src pad caps contain only:
        //     video/x-h264, stream-format={avc,avc3,byte-stream}, alignment={au,nal}
        //   (no profile, no width, no height). If d3d11h264dec is added to the pipeline and
        //   sync_state_with_parent is called at this point, the negotiation fails immediately →
        //   not-negotiated before any frame is decoded, regardless of whether gst_element_link or
        //   gst_pad_link is used to connect the two elements.
        //
        // Solution: add ONLY h264parse to the pipeline now. Install a one-shot BUFFER probe on
        //   h264parse's src pad. When the first buffer flows through (h264parse has parsed the SPS
        //   and src pad caps are now fully qualified with profile/width/height), the probe callback:
        //     1. Adds decoder to the pipeline.
        //     2. Sets its state to NULL first (clean slate).
        //     3. Calls gst_pad_link to connect h264parse src → decoder sink.
        //     4. Calls gst_element_sync_state_with_parent — now upstream caps query returns
        //        complete caps → negotiation succeeds.
        //     5. Installs a one-shot BUFFER probe on decoder src pad to connect videoSink after
        //        the first decoded output frame (decoder src caps also need to be concrete).
        //
        // This deferred approach guarantees that by the time the HW decoder is connected and
        // activated, all required caps fields are already known.

        // Add only h264parse to the pipeline; decoder will be added later in the probe callback.
        gst_bin_add(GST_BIN(_pipeline), h264parse);
        (void) gst_element_sync_state_with_parent(h264parse);

        if (!gst_element_link(src, h264parse)) {
            qCCritical(GstVideoReceiverLog) << "UDP RTP H264: unable to link valve to h264parse";
            return false;
        }

        // Keep a ref on decoder so it survives until the probe fires.
        // factory_make returns a floating ref; sink it first so the member pointer
        // holds a plain strong reference, then take an extra ref for pctx.
        _decoder = decoder;
        gst_object_ref_sink(_decoder);  // floating → strong (ref_count stays at 1)
        (void) gst_object_ref(_decoder); // +1 for member ownership → ref_count = 2

        GstPad *parseSrcPad = gst_element_get_static_pad(h264parse, "src");
        if (!parseSrcPad) {
            qCCritical(GstVideoReceiverLog) << "UDP RTP H264: failed to get h264parse src pad";
            return false;
        }

        struct ParseProbeCtx {
            GstVideoReceiver *self;
            GstElement       *decoder;  // strong ref
            GstPad           *parseSrc; // strong ref, released after linking
        };
        auto *pctx = new ParseProbeCtx{this, GST_ELEMENT(gst_object_ref(decoder)), parseSrcPad};
        // parseSrcPad ref transferred to pctx; do NOT unref here

        (void) gst_pad_add_probe(parseSrcPad,
            static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER),
            [](GstPad *pad, GstPadProbeInfo * /*info*/, gpointer user_data) -> GstPadProbeReturn {
                auto *pc = static_cast<ParseProbeCtx*>(user_data);
                GstVideoReceiver *self = pc->self;

                // ── Step 0: profile compatibility check ───────────────────────────────────────────
                // h264parse has now parsed the SPS NAL. Read the actual profile from pad current caps.
                // Hardware decoders like d3d11h264dec only support a fixed set of H.264 profiles
                // (High, Main, Baseline, etc.). Extended profiles such as High 4:2:2 or High 4:4:4
                // are NOT supported by DXVA2/D3D11 Video Acceleration.
                // If the stream profile is unsupported, fall back to avdec_h264 (software decode).
                bool profileSupported = true;
                {
                    // d3d11h264dec supported profiles (from gst-inspect output)
                    static const char* const kHwSupportedProfiles[] = {
                        "high", "progressive-high", "constrained-high",
                        "main", "constrained-baseline", "baseline", nullptr
                    };
                    GstCaps *activeCaps = gst_pad_get_current_caps(pad);
                    if (activeCaps) {
                        const GstStructure *s = gst_caps_get_structure(activeCaps, 0);
                        const gchar *profile = gst_structure_get_string(s, "profile");
                        if (profile) {
                            profileSupported = false;
                            for (int i = 0; kHwSupportedProfiles[i]; ++i) {
                                if (g_strcmp0(profile, kHwSupportedProfiles[i]) == 0) {
                                    profileSupported = true;
                                    break;
                                }
                            }
                            if (!profileSupported) {
                                qCWarning(GstVideoReceiverLog) << "UDP RTP H264: HW decoder"
                                    << GST_ELEMENT_NAME(pc->decoder)
                                    << "does not support profile" << profile
                                    << "- falling back to avdec_h264" << self->_uri;
                            }
                        }
                        gst_caps_unref(activeCaps);
                    }
                }

                // If profile is not compatible with the HW decoder, swap to avdec_h264.
                if (!profileSupported) {
                    // Release the HW decoder that was reserved for this probe.
                    // self->_decoder still holds a ref; swap it to the SW decoder.
                    gst_object_unref(pc->decoder);          // release probe ctx's ref
                    gst_clear_object(&self->_decoder);      // release member ref to HW decoder

                    GstElement *swdec = gst_element_factory_make("avdec_h264", nullptr);
                    if (!swdec) {
                        qCCritical(GstVideoReceiverLog) << "UDP RTP H264: avdec_h264 fallback failed (factory_make)";
                        gst_object_unref(pc->parseSrc);
                        delete pc;
                        return GST_PAD_PROBE_REMOVE;
                    }
                    self->_decoder = swdec;
                    // factory_make returns a floating ref; sink it first so the member
                    // pointer holds a plain strong reference, then take an extra ref for
                    // member ownership.  Mirrors the same pattern used for the HW decoder
                    // path above (gst_object_ref_sink + gst_object_ref).
                    gst_object_ref_sink(self->_decoder); // floating → strong, ref_count = 1
                    gst_object_ref(self->_decoder);      // member ownership, ref_count = 2
                    pc->decoder = swdec;                    // probe ctx borrows (will be added to pipeline below)
                    // Ref accounting:
                    //   self->_decoder: ref_count = 2 (ref_sink + ref)
                    //   gst_bin_add below: pipeline +1 (strong, floating already cleared) → ref_count = 3
                    //   gst_object_unref(dec) below: releases pc borrow → ref_count = 2 (pipeline + member)
                }

                qCDebug(GstVideoReceiverLog) << "UDP RTP H264: h264parse first buffer, connecting decoder"
                    << GST_ELEMENT_NAME(pc->decoder) << self->_uri;

                // 1. Add decoder to pipeline (state is NULL at this point)
                GstElement *dec = pc->decoder;
                gst_bin_add(GST_BIN(self->_pipeline), dec);
                // gst_bin_add takes its own ref; release pctx's ref/borrow now so the only
                // remaining refs are: pipeline's ref + self->_decoder member ref.
                gst_object_unref(dec);
                // dec is still valid (pipeline holds a ref); use it below but do NOT unref again.

                // 2. Connect h264parse src → decoder sink.
                //    Use gst_pad_link_full with GST_PAD_LINK_CHECK_NOTHING to skip all compatibility
                //    checks. The decoder sink pad is in NULL state here (not yet activated), so any
                //    caps-based check would fail even though the caps are actually compatible.
                //    The real caps negotiation happens inside gst_element_sync_state_with_parent
                //    (step 4), at which point the decoder queries upstream and receives fully-resolved
                //    caps from h264parse (profile/width/height are now known from the SPS NAL).
                GstPad *decoderSink = gst_element_get_static_pad(dec, "sink");
                if (!decoderSink) {
                    qCCritical(GstVideoReceiverLog) << "UDP RTP H264: decoder has no sink pad";
                    gst_object_unref(pc->parseSrc);
                    delete pc;
                    return GST_PAD_PROBE_REMOVE;
                }
                GstPadLinkReturn lr = gst_pad_link_full(pad, decoderSink,
                    static_cast<GstPadLinkCheck>(GST_PAD_LINK_CHECK_NOTHING));
                gst_object_unref(decoderSink);
                if (lr != GST_PAD_LINK_OK) {
                    qCCritical(GstVideoReceiverLog) << "UDP RTP H264: gst_pad_link_full h264parse ->" << GST_ELEMENT_NAME(dec) << "failed:" << lr;
                    gst_object_unref(pc->parseSrc);
                    delete pc;
                    return GST_PAD_PROBE_REMOVE;
                }

                // 3. Connect decoder src → videoSink chain BEFORE activating the decoder.
                //    The decoder src pad must have a downstream consumer before entering PLAYING,
                //    otherwise decoded frames have nowhere to go → GST_FLOW_NOT_LINKED → not-negotiated.
                //    At this point the decoder src pad caps are ANY (decoder not yet activated), but
                //    _addVideoSink uses gst_pad_link_full CHECK_NOTHING — fine because caps will be
                //    negotiated when the decoder is activated in step 4.
                GstPad *decSrcPad = gst_element_get_static_pad(dec, "src");
                if (!decSrcPad) {
                    qCCritical(GstVideoReceiverLog) << "UDP RTP H264: decoder has no src pad";
                    gst_object_unref(pc->parseSrc);
                    delete pc;
                    return GST_PAD_PROBE_REMOVE;
                }
                self->_onNewDecoderPad(decSrcPad);
                gst_object_unref(decSrcPad);

                // 4. Sync decoder state — upstream caps are now complete (profile/width/height from SPS),
                //    downstream is connected → negotiation succeeds and decoder enters PLAYING.
                (void) gst_element_sync_state_with_parent(dec);
                qCDebug(GstVideoReceiverLog) << "UDP RTP H264: decoder" << GST_ELEMENT_NAME(dec) << "connected and activated";

                gst_object_unref(pc->parseSrc);
                delete pc;
                return GST_PAD_PROBE_REMOVE; // one-shot: remove parse src probe
            },
            pctx, nullptr);

        qCDebug(GstVideoReceiverLog) << "UDP RTP H264: h264parse added, waiting for first buffer to connect" << chosenDecoder << _uri;

        // Release the local factory ref. Remaining refs:
        //   _decoder member (added above via gst_object_ref) — released in _shutdownDecodingBranch
        //   pctx->decoder (added via gst_object_ref) — released inside the probe callback
        gst_object_unref(decoder);
    }
    return true;
}

bool GstVideoReceiver::_addDecoder(GstElement *src)
{
    GstPad *srcpad = gst_element_get_static_pad(src, "src");
    if (!srcpad) {
        qCCritical(GstVideoReceiverLog) << "gst_element_get_static_pad() failed";
        return false;
    }

    GstCaps *caps = gst_pad_query_caps(srcpad, nullptr);
    if (!caps) {
        qCCritical(GstVideoReceiverLog) << "gst_pad_query_caps() failed";
        gst_clear_object(&srcpad);
        return false;
    }

    gst_clear_object(&srcpad);

    if (_uri.contains(QStringLiteral("udp://"), Qt::CaseInsensitive)) {
        gst_clear_caps(&caps);
        // For UDP streams, use fixed H264 decode chain: rtpjitterbuffer -> rtph264depay -> h264parse -> avdec_h264
        return _addDecoderUdpRtpH264(src);
    }

    _decoder = _makeDecoder();
    if (!_decoder) {
        qCCritical(GstVideoReceiverLog) << "_makeDecoder() failed";
        gst_clear_caps(&caps);
        return false;
    }

    (void) gst_object_ref(_decoder);

    gst_clear_caps(&caps);

    (void) gst_bin_add(GST_BIN(_pipeline), _decoder);
    (void) gst_element_sync_state_with_parent(_decoder);

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-with-decoder");

    GstElement *decoderInput = src;
    // For UDP streams, parsebin has already depayloaded the RTP stream into raw video/x-h264.
    // Skip the decoder capsfilter to let decodebin3 negotiate freely with the upstream caps.
    const bool skipCapsFilter = _uri.contains(QStringLiteral("udp://"), Qt::CaseInsensitive);
    if (!skipCapsFilter && _decoderCapsFilter) {
        if (!gst_element_link(src, _decoderCapsFilter)) {
            qCCritical(GstVideoReceiverLog) << "Unable to link valve to decoder capsfilter";
            return false;
        }
        decoderInput = _decoderCapsFilter;
    }
    if (!gst_element_link(decoderInput, _decoder)) {
        qCCritical(GstVideoReceiverLog) << "Unable to link decoder";
        return false;
    }

    qCDebug(GstVideoReceiverLog) << "_addDecoder: linked decoderInput -> decodebin3, checking for src pads" << _uri;

    // Debug: Check valve's src pad caps
    GstPad *valveSrcPad = gst_element_get_static_pad(src, "src");
    if (valveSrcPad) {
        GstCaps *valveCaps = gst_pad_query_caps(valveSrcPad, nullptr);
        if (valveCaps) {
            gchar *capsStr = gst_caps_to_string(valveCaps);
            qCDebug(GstVideoReceiverLog) << "_addDecoder: valve src pad caps:" << (capsStr ? capsStr : "null") << _uri;
            g_free(capsStr);
            gst_caps_unref(valveCaps);
        }
        gst_object_unref(valveSrcPad);
    }

    GstPad *srcPad = nullptr;
    GstIterator *it = gst_element_iterate_src_pads(_decoder);
    GValue vpad = G_VALUE_INIT;
    switch (gst_iterator_next(it, &vpad)) {
        case GST_ITERATOR_OK:
            srcPad = GST_PAD(g_value_get_object(&vpad));
            (void) gst_object_ref(srcPad);
            (void) g_value_reset(&vpad);
            break;
        case GST_ITERATOR_RESYNC:
            gst_iterator_resync(it);
            break;
        default:
            break;
    }
    g_value_unset(&vpad);
    gst_iterator_free(it);

    if (srcPad) {
        qCDebug(GstVideoReceiverLog) << "_addDecoder: decoder already has src pad, calling _onNewDecoderPad directly" << _uri;
        _onNewDecoderPad(srcPad);
    } else {
        qCDebug(GstVideoReceiverLog) << "_addDecoder: waiting for decoder pad-added signal" << _uri;
        (void) g_signal_connect(_decoder, "pad-added", G_CALLBACK(_onNewPad), this);
    }

    gst_clear_object(&srcPad);
    return true;
}

bool GstVideoReceiver::_addVideoSink(GstPad *pad)
{
    GstCaps *caps = gst_pad_query_caps(pad, nullptr);

    // Check whether the decoder outputs D3D11 memory (e.g. d3d11h264dec outputs
    // video/x-raw(memory:D3D11Memory)).
    //
    // IMPORTANT: d3d11download src pad template ALSO includes video/x-raw(memory:D3D11Memory),
    // so simply linking d3d11download → videoconvert does NOT guarantee system memory output.
    // GStreamer's caps negotiation may still select the D3D11Memory path, making videoconvert
    // fail at runtime.
    //
    // Correct D3D11 sink chain:
    //   d3d11h264dec → d3d11download → capsfilter(video/x-raw,format=NV12) → qml6glsink
    //
    // The explicit capsfilter(video/x-raw,format=NV12) forces d3d11download to output plain
    // system memory NV12, which qml6glsink accepts natively (no extra videoconvert needed).
    //
    // For software decoders (avdec_h264, decodebin3 path):
    //   decoder → videoconvert → capsfilter(video/x-raw,format=I420) → qml6glsink
    bool needsD3D11Download = false;
    if (caps) {
        gchar *capsStr = gst_caps_to_string(caps);
        if (capsStr) {
            needsD3D11Download = (g_strstr_len(capsStr, -1, "memory:D3D11Memory") != nullptr);
            qCDebug(GstVideoReceiverLog) << "_addVideoSink: decoder pad caps:" << capsStr
                                         << "needsD3D11Download:" << needsD3D11Download << _uri;
            g_free(capsStr);
        }
    }

    if (needsD3D11Download) {
        // ── D3D11 memory path ────────────────────────────────────────────────────────────────────
        // Chain: d3d11h264dec src → d3d11download → capsfilter(video/x-raw,NV12) → qml6glsink
        _d3d11Download = gst_element_factory_make("d3d11download", nullptr);
        if (!_d3d11Download) {
            qCCritical(GstVideoReceiverLog) << "_addVideoSink: d3d11download not available";
            gst_clear_caps(&caps);
            return false;
        }

        _videoCapsFilter = gst_element_factory_make("capsfilter", nullptr);
        if (!_videoCapsFilter) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('capsfilter') failed";
            gst_clear_object(&_d3d11Download);
            gst_clear_caps(&caps);
            return false;
        }
        // Force output to plain system memory NV12 so qml6glsink receives a known format.
        // This capsfilter makes d3d11download select the system-memory output path.
        GstCaps *nv12Caps = gst_caps_from_string("video/x-raw,format=NV12");
        if (nv12Caps) {
            g_object_set(_videoCapsFilter, "caps", nv12Caps, nullptr);
            gst_caps_unref(nv12Caps);
        }

        // Acquire an explicit ref for each member pointer before gst_bin_add_many.
        // gst_bin_add consumes the floating ref of factory-made elements, so without
        // an extra ref the member pointer would become a dangling/over-freed reference
        // once gst_bin_remove releases the pipeline's ref during teardown.
        (void) gst_object_ref(_d3d11Download);
        (void) gst_object_ref(_videoCapsFilter);
        (void) gst_object_ref(_videoSink);
        (void) gst_bin_add_many(GST_BIN(_pipeline), _d3d11Download, _videoCapsFilter, _videoSink, nullptr);
        (void) gst_element_sync_state_with_parent(_d3d11Download);
        (void) gst_element_sync_state_with_parent(_videoCapsFilter);

        // Connect decoder src → d3d11download (skip caps check: decoder not yet activated)
        GstPad *dlSink = gst_element_get_static_pad(_d3d11Download, "sink");
        bool linkOk = dlSink && (gst_pad_link_full(pad, dlSink,
                static_cast<GstPadLinkCheck>(GST_PAD_LINK_CHECK_NOTHING)) == GST_PAD_LINK_OK);
        gst_clear_object(&dlSink);

        // Connect d3d11download → capsfilter(NV12) → qml6glsink
        if (linkOk) {
            linkOk = gst_element_link_many(_d3d11Download, _videoCapsFilter, _videoSink, nullptr);
        }

        if (!linkOk) {
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoSink);
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoCapsFilter);
            (void) gst_bin_remove(GST_BIN(_pipeline), _d3d11Download);
            gst_clear_object(&_videoCapsFilter);
            gst_clear_object(&_d3d11Download);
            qCCritical(GstVideoReceiverLog) << "Unable to link D3D11 video sink chain";
            gst_clear_caps(&caps);
            return false;
        }
        // _videoConvert is unused in D3D11 path; leave it null.
        _videoConvert = nullptr;

    } else {
        // ── Software decoder path ────────────────────────────────────────────────────────────────
        // Chain: avdec_h264 src → videoconvert → qgcvideosinkbin(glsinkbin→glupload→qml6glsink)
        //
        // NOTE: No capsfilter is used here. avdec_h264 may output various YUV formats depending
        // on the H.264 profile (e.g. YUV420P for Baseline/Main/High, YUV422P for High 4:2:2,
        // YUV444P for High 4:4:4). The glsinkbin inside qgcvideosinkbin handles format conversion
        // via glupload + glcolorconvert internally, so any video/x-raw format is accepted.
        _videoConvert = gst_element_factory_make("videoconvert", nullptr);
        if (!_videoConvert) {
            qCCritical(GstVideoReceiverLog) << "gst_element_factory_make('videoconvert') failed";
            gst_clear_caps(&caps);
            return false;
        }
        // _videoCapsFilter is unused in the SW path; leave it null.
        _videoCapsFilter = nullptr;

        // Same as D3D11 path: acquire an explicit ref for each member pointer.
        (void) gst_object_ref(_videoConvert);
        (void) gst_object_ref(_videoSink);
        (void) gst_bin_add_many(GST_BIN(_pipeline), _videoConvert, _videoSink, nullptr);
        (void) gst_element_sync_state_with_parent(_videoConvert);

        // Link decoder pad → videoconvert.
        // Use CHECK_NOTHING: decoder src pad may still be in NULL state (not yet activated)
        // when this is called from the deferred-connect probe, so caps-based checks would
        // spuriously fail. Actual negotiation happens when the decoder is activated.
        GstPad *vcSink = gst_element_get_static_pad(_videoConvert, "sink");
        if (!vcSink || gst_pad_link_full(pad, vcSink,
                static_cast<GstPadLinkCheck>(GST_PAD_LINK_CHECK_NOTHING)) != GST_PAD_LINK_OK) {
            gst_clear_object(&vcSink);
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoSink);
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoConvert);
            gst_clear_object(&_videoConvert);
            qCCritical(GstVideoReceiverLog) << "Unable to link decoder pad to videoconvert";
            gst_clear_caps(&caps);
            return false;
        }
        gst_object_unref(vcSink);

        if (!gst_element_link(_videoConvert, _videoSink)) {
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoSink);
            (void) gst_bin_remove(GST_BIN(_pipeline), _videoConvert);
            gst_clear_object(&_videoConvert);
            qCCritical(GstVideoReceiverLog) << "Unable to link videoconvert -> video sink";
            gst_clear_caps(&caps);
            return false;
        }
    }

    g_object_set(_videoSink,
                 "widget", _widget,
                 "sync", (_buffer >= 0),
                 NULL);

    (void) gst_element_sync_state_with_parent(_videoSink);

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-with-videosink");

    // Determine video size. Errors here are non-fatal.
    QSize videoSize;
    do {
        if (!_decoderValve) {
            qCCritical(GstVideoReceiverLog) << "Unable to determine video size - _decoderValve is NULL" << _uri;
            break;
        }

        GstPad *valveSrcPad = gst_element_get_static_pad(_decoderValve, "src");
        if (!valveSrcPad) {
            qCCritical(GstVideoReceiverLog) << "gst_element_get_static_pad() failed";
            break;
        }

        GstCaps *valveSrcPadCaps = gst_pad_query_caps(valveSrcPad, nullptr);
        if (!valveSrcPadCaps) {
            qCCritical(GstVideoReceiverLog) << "gst_pad_query_caps() failed";
            gst_clear_object(&valveSrcPad);
            break;
        }

        const GstStructure *structure = gst_caps_get_structure(valveSrcPadCaps, 0);
        if (!structure) {
            qCCritical(GstVideoReceiverLog) << "Unable to determine video size - structure is NULL" << _uri;
            gst_clear_object(&valveSrcPad);
            break;
        }

        gint width = 0;
        gint height = 0;
        (void) gst_structure_get_int(structure, "width", &width);
        (void) gst_structure_get_int(structure, "height", &height);
        videoSize.setWidth(width);
        videoSize.setHeight(height);

        gst_clear_caps(&valveSrcPadCaps);
        gst_clear_object(&valveSrcPad);
    } while (false);
    _dispatchSignal([this, videoSize]() { emit videoSizeChanged(videoSize); });

    gst_clear_caps(&caps);
    return true;
}

void GstVideoReceiver::_noteTeeFrame()
{
    _lastSourceFrameTime = QDateTime::currentSecsSinceEpoch();
}

void GstVideoReceiver::_noteVideoSinkFrame()
{
    _lastVideoFrameTime = QDateTime::currentSecsSinceEpoch();
    if (!_decoding) {
        _decoding = true;
        qCDebug(GstVideoReceiverLog) << "Decoding started";
        _dispatchSignal([this]() { emit decodingChanged(_decoding); });
    }
}

void GstVideoReceiver::_noteEndOfStream()
{
    _endOfStream = true;
}

bool GstVideoReceiver::_unlinkBranch(GstElement *from)
{
    GstPad *src = gst_element_get_static_pad(from, "src");
    if (!src) {
        qCCritical(GstVideoReceiverLog) << "gst_element_get_static_pad() failed";
        return false;
    }

    GstPad *sink = gst_pad_get_peer(src);
    if (!sink) {
        gst_clear_object(&src);
        qCCritical(GstVideoReceiverLog) << "gst_pad_get_peer() failed";
        return false;
    }

    if (!gst_pad_unlink(src, sink)) {
        gst_clear_object(&src);
        gst_clear_object(&sink);
        qCCritical(GstVideoReceiverLog) << "gst_pad_unlink() failed";
        return false;
    }

    gst_clear_object(&src);

    // Send EOS at the beginning of the branch
    const gboolean ret = gst_pad_send_event(sink, gst_event_new_eos());

    gst_clear_object(&sink);

    if (!ret) {
        qCCritical(GstVideoReceiverLog) << "Branch EOS was NOT sent";
        return false;
    }

    qCDebug(GstVideoReceiverLog) << "Branch EOS was sent";

    return true;
}

void GstVideoReceiver::_shutdownDecodingBranch(bool pipelineAlreadyNull)
{
    // pipelineAlreadyNull is set to true when called from stop(), where
    // gst_element_set_state(_pipeline, NULL) has already been issued before this
    // function.  In that case the pipeline has cascaded NULL to all children, so
    // we must NOT call gst_bin_remove / set_state again (double-free).
    // When called from the hot-swap path (pipeline still PLAYING) the flag is
    // false and we perform the full graceful detach cycle.

    auto removeElement = [this, pipelineAlreadyNull](GstElement *&elem) {
        if (!elem) return;
        GstObject *par = gst_element_get_parent(elem);
        if (par) {
            // set_state(NULL) is only needed when the pipeline is still running;
            // when pipelineAlreadyNull=true the pipeline already cascaded NULL.
            // gst_bin_remove is always needed to detach the element from its parent
            // so that the member's gst_clear_object can be the final unref.
            if (!pipelineAlreadyNull) {
                (void) gst_element_set_state(elem, GST_STATE_NULL);
            }
            (void) gst_bin_remove(GST_BIN(_pipeline), elem);  // releases pipeline's ref & clears parent
            gst_object_unref(par);
        }
        // Release the member reference.
        gst_clear_object(&elem);
    };

    removeElement(_decoder);

    if (_videoSinkProbeId != 0) {
        if (_videoSink) {
            GstPad *sinkpad = gst_element_get_static_pad(_videoSink, "sink");
            if (sinkpad) {
                gst_pad_remove_probe(sinkpad, _videoSinkProbeId);
                gst_clear_object(&sinkpad);
            }
        }
        _videoSinkProbeId = 0;
    }

    _lastVideoFrameTime = 0;

    // Remove the downstream chain in reverse dataflow order to avoid
    // dangling pad links causing spurious errors during teardown.
    removeElement(_videoCapsFilter);
    removeElement(_d3d11Download);
    removeElement(_videoConvert);
    removeElement(_videoSink);

    _removingDecoder = false;

    if (_decoding) {
        _decoding = false;
        qCDebug(GstVideoReceiverLog) << "Decoding stopped";
        _dispatchSignal([this]() { emit decodingChanged(_decoding); });
    }

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-decoding-stopped");
}

void GstVideoReceiver::_shutdownRecordingBranch()
{
    gst_bin_remove(GST_BIN(_pipeline), _fileSink);
    gst_element_set_state(_fileSink, GST_STATE_NULL);
    gst_clear_object(&_fileSink);

    _removingRecorder = false;

    if (_recording) {
        _recording = false;
        qCDebug(GstVideoReceiverLog) << "Recording stopped";
        _dispatchSignal([this]() { emit recordingChanged(_recording); });
    }

    GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(_pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "pipeline-recording-stopped");
}

bool GstVideoReceiver::_needDispatch()
{
    return _worker->needDispatch();
}

void GstVideoReceiver::_dispatchSignal(Task emitter)
{
    _signalDepth += 1;

    // QElapsedTimer timer;
    // timer.start();

    emitter();

    // qCDebug(GstVideoReceiverLog) << "Task took" << timer.elapsed() << "ms";

    _signalDepth -= 1;
}

gboolean GstVideoReceiver::_onBusMessage(GstBus * /* bus */, GstMessage *msg, gpointer data)
{
    if (!msg || !data) {
        qCCritical(GstVideoReceiverLog) << "Invalid parameters in _onBusMessage: msg=" << msg << "data=" << data;
        return TRUE;
    }

    GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(data);

    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        gchar *debug;
        GError *error;
        gst_message_parse_error(msg, &error, &debug);

        if (debug) {
            qCDebug(GstVideoReceiverLog) << "GStreamer debug:" << debug;
            g_clear_pointer(&debug, g_free);
        }

        if (error) {
            qCCritical(GstVideoReceiverLog) << "GStreamer error:" << error->message;
            g_clear_error(&error);
        }

        pThis->_worker->dispatch([pThis]() {
            qCDebug(GstVideoReceiverLog) << "Stopping because of error";
            pThis->stop();
        });
        break;
    }
    case GST_MESSAGE_EOS:
        pThis->_worker->dispatch([pThis]() {
            qCDebug(GstVideoReceiverLog) << "Received EOS";
            pThis->_handleEOS();
        });
        break;
    case GST_MESSAGE_ELEMENT: {
        const GstStructure *structure = gst_message_get_structure(msg);
        if (!gst_structure_has_name(structure, "GstBinForwarded")) {
            break;
        }

        GstMessage *forward_msg = nullptr;
        gst_structure_get(structure, "message", GST_TYPE_MESSAGE, &forward_msg, NULL);
        if (!forward_msg) {
            break;
        }

        if (GST_MESSAGE_TYPE(forward_msg) == GST_MESSAGE_EOS) {
            pThis->_worker->dispatch([pThis]() {
                qCDebug(GstVideoReceiverLog) << "Received branch EOS";
                pThis->_handleEOS();
            });
        }

        gst_clear_message(&forward_msg);
        break;
    }
    default:
        break;
    }

    return TRUE;
}

void GstVideoReceiver::_onNewPad(GstElement *element, GstPad *pad, gpointer data)
{
    GstVideoReceiver *self = static_cast<GstVideoReceiver*>(data);

    qCDebug(GstVideoReceiverLog) << "_onNewPad triggered" << self->_uri;

    if (element == self->_source) {
        self->_onNewSourcePad(pad);
    } else if (element == self->_decoder) {
        self->_onNewDecoderPad(pad);
    } else {
        qCDebug(GstVideoReceiverLog) << "Unexpected call!";
    }
}

void GstVideoReceiver::_wrapWithGhostPad(GstElement *element, GstPad *pad, gpointer data)
{
    Q_UNUSED(data)

    gchar *name = gst_pad_get_name(pad);
    if (!name) {
        qCCritical(GstVideoReceiverLog) << "gst_pad_get_name() failed";
        return;
    }

    GstPad *ghostpad = gst_ghost_pad_new(name, pad);
    if (!ghostpad) {
        qCCritical(GstVideoReceiverLog) << "gst_ghost_pad_new() failed";
        g_clear_pointer(&name, g_free);
        return;
    }

    g_clear_pointer(&name, g_free);

    (void) gst_pad_set_active(ghostpad, TRUE);

    if (!gst_element_add_pad(GST_ELEMENT_PARENT(element), ghostpad)) {
        qCCritical(GstVideoReceiverLog) << "gst_element_add_pad() failed";
    }
}

void GstVideoReceiver::_linkPad(GstElement *element, GstPad *pad, gpointer data)
{
    gchar *name = gst_pad_get_name(pad);
    if (!name) {
        qCCritical(GstVideoReceiverLog) << "gst_pad_get_name() failed";
        return;
    }

    if (!gst_element_link_pads(element, name, GST_ELEMENT(data), "sink")) {
        qCCritical(GstVideoReceiverLog) << "gst_element_link_pads() failed";
    }

    g_clear_pointer(&name, g_free);
}

gboolean GstVideoReceiver::_padProbe(GstElement *element, GstPad *pad, gpointer user_data)
{
    Q_UNUSED(element)

    int *probeRes = static_cast<int*>(user_data);
    *probeRes |= 1;

    GstCaps *filter = gst_caps_from_string("application/x-rtp");
    if (filter) {
        GstCaps *caps = gst_pad_query_caps(pad, nullptr);
        if (caps) {
            if (!gst_caps_is_any(caps) && gst_caps_can_intersect(caps, filter)) {
                *probeRes |= 2;
            }

            gst_clear_caps(&caps);
        }

        gst_clear_caps(&filter);
    }

    return TRUE;
}

GstPadProbeReturn GstVideoReceiver::_teeProbe(GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
    Q_UNUSED(pad); Q_UNUSED(info)

    if (user_data) {
        GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(user_data);
        pThis->_noteTeeFrame();
    }

    return GST_PAD_PROBE_OK;
}

GstPadProbeReturn GstVideoReceiver::_udpsrcProbe(GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
    Q_UNUSED(pad); Q_UNUSED(info)
    if (user_data) {
        GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(user_data);
        pThis->_udpsrcRecvCount.fetchAndAddRelaxed(1);
    }
    return GST_PAD_PROBE_OK;
}

GstPadProbeReturn GstVideoReceiver::_videoSinkProbe(GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
    Q_UNUSED(pad); Q_UNUSED(info)

    if (user_data) {
        GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(user_data);

        if (pThis->_resetVideoSink) {
            pThis->_resetVideoSink = false;

#if 0 // FIXME: this makes MPEG2-TS playing smooth but breaks RTSP
           gst_pad_send_event(pad, gst_event_new_flush_start());
           gst_pad_send_event(pad, gst_event_new_flush_stop(TRUE));

           GstBuffer* buf;

           if ((buf = gst_pad_probe_info_get_buffer(info)) != nullptr) {
               GstSegment* seg;

               if ((seg = gst_segment_new()) != nullptr) {
                   gst_segment_init(seg, GST_FORMAT_TIME);

                   seg->start = buf->pts;

                   gst_pad_send_event(pad, gst_event_new_segment(seg));

                   gst_segment_free(seg);
                   seg = nullptr;
               }

               gst_pad_set_offset(pad, -static_cast<gint64>(buf->pts));
           }
#endif
        }

        pThis->_noteVideoSinkFrame();
    }

    return GST_PAD_PROBE_OK;
}

GstPadProbeReturn GstVideoReceiver::_eosProbe(GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
    Q_UNUSED(pad);
    Q_ASSERT(user_data);

    if (info) {
        const GstEvent *event = gst_pad_probe_info_get_event(info);
        if (GST_EVENT_TYPE(event) == GST_EVENT_EOS) {
            GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(user_data);
            pThis->_noteEndOfStream();
        }
    }

    return GST_PAD_PROBE_OK;
}

GstPadProbeReturn GstVideoReceiver::_keyframeWatch(GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
    if (!info || !user_data) {
        qCCritical(GstVideoReceiverLog) << "Invalid arguments";
        return GST_PAD_PROBE_DROP;
    }

    GstBuffer *buf = gst_pad_probe_info_get_buffer(info);
    if (GST_BUFFER_FLAG_IS_SET(buf, GST_BUFFER_FLAG_DELTA_UNIT)) {
        // wait for a keyframe
        return GST_PAD_PROBE_DROP;
    }

    // set media file '0' offset to current timeline position - we don't want to touch other elements in the graph, except these which are downstream!
    gst_pad_set_offset(pad, -static_cast<gint64>(buf->pts));

    qCDebug(GstVideoReceiverLog) << "Got keyframe, stop dropping buffers";

    GstVideoReceiver *pThis = static_cast<GstVideoReceiver*>(user_data);
    pThis->_dispatchSignal([pThis]() { emit pThis->recordingStarted(pThis->recordingOutput()); });

    return GST_PAD_PROBE_REMOVE;
}

GstVideoWorker::GstVideoWorker(QObject *parent)
    : QThread(parent)
{
    // qCDebug(GstVideoReceiverLog) << this;
}

GstVideoWorker::~GstVideoWorker()
{
    // qCDebug(GstVideoReceiverLog) << this;
}

bool GstVideoWorker::needDispatch() const
{
    return (QThread::currentThread() != this);
}

void GstVideoWorker::dispatch(Task task)
{
    QMutexLocker lock(&_taskQueueSync);
    _taskQueue.enqueue(task);
    _taskQueueUpdate.wakeOne();
}

void GstVideoWorker::shutdown()
{
    if (needDispatch()) {
        dispatch([this]() { _shutdown = true; });
        (void) QThread::wait(2000);
    } else {
        QThread::quit();
    }
}

void GstVideoWorker::run()
{
    while (!_shutdown) {
        _taskQueueSync.lock();

        while (_taskQueue.isEmpty()) {
            _taskQueueUpdate.wait(&_taskQueueSync);
        }

        const Task task = _taskQueue.dequeue();

        _taskQueueSync.unlock();

        task();
    }
}
#include "moc_GstVideoReceiver.cpp"
