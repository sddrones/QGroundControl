#pragma once

#include <QtCore/QLoggingCategory>
#include <QtCore/QObject>
#include <QtCore/QRunnable>
#include <QtCore/QSize>
#include <QtCore/QVariantList>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

#include "StrikeIntercept.h"

Q_DECLARE_LOGGING_CATEGORY(VideoManagerLog)

class QQuickWindow;
class FinishVideoInitialization;
class SubtitleWriter;
class Vehicle;
class VideoReceiver;
class VideoSettings;
class FlyViewSettings;
class OnlyDigitalUdpBridge;
class StrikeTargetUdpBridge;
class StrikeMissionController;

class VideoManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("Vehicle.h")
    Q_MOC_INCLUDE("StrikeMissionController.h")

    Q_PROPERTY(bool     gstreamerEnabled        READ gstreamerEnabled                           CONSTANT)
    Q_PROPERTY(bool     qtmultimediaEnabled     READ qtmultimediaEnabled                        CONSTANT)
    Q_PROPERTY(bool     uvcEnabled              READ uvcEnabled                                 CONSTANT)
    Q_PROPERTY(bool     autoStreamConfigured    READ autoStreamConfigured                       NOTIFY autoStreamConfiguredChanged)
    Q_PROPERTY(bool     decoding                READ decoding                                   NOTIFY decodingChanged)
    Q_PROPERTY(bool     fullScreen              READ fullScreen             WRITE setfullScreen NOTIFY fullScreenChanged)
    Q_PROPERTY(bool     hasThermal              READ hasThermal                                 NOTIFY decodingChanged)
    Q_PROPERTY(bool     hasVideo                READ hasVideo                                   NOTIFY hasVideoChanged)
    Q_PROPERTY(bool     isStreamSource          READ isStreamSource                             NOTIFY isStreamSourceChanged)
    Q_PROPERTY(bool     isUvc                   READ isUvc                                      NOTIFY isUvcChanged)
    Q_PROPERTY(bool     recording               READ recording                                  NOTIFY recordingChanged)
    Q_PROPERTY(bool     streaming               READ streaming                                  NOTIFY streamingChanged)
    Q_PROPERTY(double   aspectRatio             READ aspectRatio                                NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   hfov                    READ hfov                                       NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   thermalAspectRatio      READ thermalAspectRatio                         NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   thermalHfov             READ thermalHfov                                NOTIFY aspectRatioChanged)
    Q_PROPERTY(QSize    videoSize               READ videoSize                                  NOTIFY videoSizeChanged)
    Q_PROPERTY(QString  imageFile               READ imageFile                                  NOTIFY imageFileChanged)
    Q_PROPERTY(QString  uvcVideoSourceID        READ uvcVideoSourceID                           NOTIFY uvcVideoSourceIDChanged)

    /// Latest OnlyDigital UDP JSON payload (timestampUnixMs filtered in C++)
    Q_PROPERTY(QString onlyDigitalLatestJson READ onlyDigitalLatestJson NOTIFY onlyDigitalLatestJsonChanged)
    Q_PROPERTY(bool strikeTargetTrackingEnabled READ strikeTargetTrackingEnabled NOTIFY strikeTargetTrackingEnabledChanged)
    Q_PROPERTY(QGeoCoordinate strikeTargetLatestCoordinate READ strikeTargetLatestCoordinate NOTIFY strikeTargetLatestCoordinateChanged)
    Q_PROPERTY(QVariantList strikeTargetTrajectory READ strikeTargetTrajectory NOTIFY strikeTargetTrajectoryChanged)
    Q_PROPERTY(QVariantList strikeTargetTrajectorySegments READ strikeTargetTrajectorySegments NOTIFY strikeTargetTrajectoryChanged)
    Q_PROPERTY(QString strikeTargetLatestTargetId READ strikeTargetLatestTargetId NOTIFY strikeTargetLatestTargetIdChanged)
    Q_PROPERTY(StrikeMissionController *strikeMission READ strikeMission CONSTANT)

public:
    explicit VideoManager(QObject *parent = nullptr);
    ~VideoManager();

    friend class FinishVideoInitialization;

    static VideoManager *instance();

    Q_INVOKABLE void grabImage(const QString &imageFile = QString());
    Q_INVOKABLE void startRecording(const QString &videoFile = QString());
    Q_INVOKABLE void startVideo();
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE void stopVideo();
    Q_INVOKABLE QString loadVideoTelemetryOverlayLayout() const;
    Q_INVOKABLE QString telemetryLinkTransportLabel(Vehicle *vehicle) const;

    Q_INVOKABLE void sendOnlyDigitalJson(const QString& jsonStr);
    Q_INVOKABLE void clearStrikeTargetTrack();

    void init(QQuickWindow *mainWindow);
    void cleanup();
    bool autoStreamConfigured() const;
    bool decoding() const { return _decoding; }
    bool fullScreen() const { return _fullScreen; }
    bool hasThermal() const;
    bool hasVideo() const;
    bool isStreamSource() const;
    bool isUvc() const;
    bool recording() const { return _recording; }
    bool streaming() const { return _streaming; }
    double aspectRatio() const;
    double hfov() const;
    double thermalAspectRatio() const;
    double thermalHfov() const;
    QSize videoSize() const { return _videoSize; }
    QString imageFile() const { return _imageFile; }
    QString uvcVideoSourceID() const { return _uvcVideoSourceID; }
    QString onlyDigitalLatestJson() const { return _onlyDigitalLatestJson; }
    bool strikeTargetTrackingEnabled() const { return _strikeTargetTrackingEnabled; }
    QGeoCoordinate strikeTargetLatestCoordinate() const { return _strikeTargetLatestCoordinate; }
    QVariantList strikeTargetTrajectory() const { return _strikeTargetTrajectory; }
    QVariantList strikeTargetTrajectorySegments() const { return _strikeTargetTrajectorySegments; }
    QString strikeTargetLatestTargetId() const { return _strikeTargetLatestTargetId; }
    StrikeIntercept::Kinematics strikeTargetKinematics() const { return _strikeTargetKinematics; }
    StrikeMissionController *strikeMission() const { return _strikeMission; }
    void setfullScreen(bool on);
    static bool gstreamerEnabled();
    static bool qtmultimediaEnabled();
    static bool uvcEnabled();

signals:
    void aspectRatioChanged();
    void autoStreamConfiguredChanged();
    void decodingChanged();
    void fullScreenChanged();
    void hasVideoChanged();
    void imageFileChanged(const QString &filename);
    void isAutoStreamChanged();
    void isStreamSourceChanged();
    void isUvcChanged();
    void recordingChanged(bool recording);
    void recordingStarted(const QString &filename);
    void streamingChanged();
    void uvcVideoSourceIDChanged();
    void videoSizeChanged();

    void onlyDigitalLatestJsonChanged();
    void strikeTargetTrackingEnabledChanged();
    void strikeTargetLatestCoordinateChanged();
    void strikeTargetTrajectoryChanged();
    void strikeTargetLatestTargetIdChanged();
    void strikeTargetAppeared(const QString &targetId);
    void strikeTargetDisappeared(const QString &targetId);

private slots:
    void _communicationLostChanged(bool communicationLost);
    void _setActiveVehicle(Vehicle *vehicle);
    void _videoSourceChanged();
    void _applyOnlyDigitalUdpBridgeSettings();
    void _applyStrikeTargetSettings();

private:
    void _initAfterQmlIsReady();
    void _initVideoReceiver(VideoReceiver *receiver, QQuickWindow *window);
    bool _updateAutoStream(VideoReceiver *receiver);
    bool _updateUVC(VideoReceiver *receiver);
    bool _updateSettings(VideoReceiver *receiver);
    bool _updateVideoUri(VideoReceiver *receiver, const QString &uri);
    void _restartAllVideos();
    void _restartVideo(VideoReceiver *receiver);
    void _startReceiver(VideoReceiver *receiver);
    void _stopReceiver(VideoReceiver *receiver);
    static void _cleanupOldVideos();

    QList<VideoReceiver*> _videoReceivers;

    SubtitleWriter *_subtitleWriter = nullptr;
    VideoSettings *_videoSettings = nullptr;
    FlyViewSettings *_flyViewSettings = nullptr;

    bool _initialized = false;
    bool _initAfterQmlIsReadyDone = false;
    bool _fullScreen = false;
    QAtomicInteger<bool> _decoding = false;
    QAtomicInteger<bool> _recording = false;
    QAtomicInteger<bool> _streaming = false;
    QSize _videoSize;
    QString _imageFile;
    QString _uvcVideoSourceID;
    Vehicle *_activeVehicle = nullptr;
    QQuickWindow *_mainWindow = nullptr;

    OnlyDigitalUdpBridge* _onlyDigitalUdpBridge = nullptr;
    QString _onlyDigitalLatestJson;
    StrikeTargetUdpBridge *_strikeTargetUdpBridge = nullptr;
    StrikeMissionController *_strikeMission = nullptr;
    bool _strikeTargetTrackingEnabled = false;
    QGeoCoordinate _strikeTargetLatestCoordinate;
    StrikeIntercept::Kinematics _strikeTargetKinematics;
    QVariantList _strikeTargetTrajectory;
    QVariantList _strikeTargetTrajectorySegments;
    QString _strikeTargetLatestTargetId;
};

/*===========================================================================*/

class FinishVideoInitialization : public QRunnable
{
public:
    FinishVideoInitialization();
    ~FinishVideoInitialization();

    void run() final;
};
