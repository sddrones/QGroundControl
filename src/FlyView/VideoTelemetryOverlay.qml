import QtQuick

import QGroundControl
import QGroundControl.Controls

/// MAVLink telemetry OSD over video. Layout JSON uses video-pixel coordinates (reference size from file or stream).
Item {
    id: root

    component OverlayLabel: QGCLabel {
        // Keep overlay labels pixel-sized only to avoid point/pixel conflicts.
        font.pointSize: -1
    }

    anchors.fill: parent
    enabled: true
    visible: true

    property real videoContentX: 0
    property real videoContentY: 0
    property real videoContentW: 0
    property real videoContentH: 0

    property var _layout: ({ version: 1, referenceWidth: 0, referenceHeight: 0, items: [] })
    property var _items: []

    readonly property var _vehicle: QGroundControl.multiVehicleManager.activeVehicle

    readonly property var _mock: ({
            groundSpeed: "0.0m/s",
            altitudeRelative: "0.0m",
            batteryPercent: "99%",
            batteryVoltageCurrent: "0.0V 0.0A",
            gpsCount: "0",
            gpsAccuracy: "0.0m",
            linkTransport: "FIBER",
            rcFmPercent: "FM 100db",
            flightTime: "00:00:00",
            waypointDistanceAndIndex: "0m →0",
            heading: "0.0°"
        })

    property bool _localTelemetryEnabled: true
    property var _telemetryCache: ({})
    property bool _telemetryCacheValid: false
    // For debugging: disable OnlyDigital JSON sending (TX) while keeping RX/apply active.
    property bool _udpTxEnabled: false
    property string _udpTxHost: "127.0.0.1"
    property int _udpTxPort: 5601
    property int _udpTxLogEveryN: 1
    property int _udpTxPktCounter: 0
    property bool _udpRxEnabled: true
    property int _udpRxPort: 5601
    property int _udpFreshWindowMs: 500
    property bool _udpRxLogJsonEnabled: true
    property double _udpLastAppliedTimestampUnixMs: 0
    property string _onlyDigitalLastJsonApplied: ""
    // OnlyDigital: before the first successfully applied UDP packet,
    // keep the whole OSD hidden (avoid showing _mock/default values).
    property bool _onlyDigitalEverReceived: false
    property int _udpRxPktCounter: 0
    property int _udpRxLogEveryN: 10
    property string _defaultZoomFactorText: "1"
    property string _defaultVideoRotateDegText: "7"
    property bool _centerCrossValid: false
    property real _centerCrossX: 0
    property real _centerCrossY: 0
    property int _hitStateValue: 0
    property bool _primaryTargetValid: false
    property real _primaryTargetX: 0
    property real _primaryTargetY: 0
    property real _primaryTargetW: 0
    property real _primaryTargetH: 0
    property bool _secondaryTargetValid: false
    property real _secondaryTargetX: 0
    property real _secondaryTargetY: 0
    property real _secondaryTargetW: 0
    property real _secondaryTargetH: 0
    property bool _tcrValid: false
    property real _tcrX: 0
    property real _tcrY: 0
    property real _tcrW: 0
    property real _tcrH: 0
    property bool _aiMode: false
    property bool _skelRangeValid: false
    property real _skelRangeX: 0
    property real _skelRangeY: 0
    property real _skelRangeW: 0
    property real _skelRangeH: 0
    property var _aiRtRects: []
    property var _simState: ({
            gs: 16.0,
            alt: 120.0,
            batteryPct: 99.0,
            volt: 22.5,
            amp: 50.0,
            gpsCount: 23.0,
            gpsAcc: 0.9,
            rcFm: 95.0,
            flightSec: 15 * 60 + 20,
            wpDist: 12.1,
            wpIndex: 23.5,
            heading: 0.0,
            zoom: 1.5,
            videoRot: 7.5,
            dz: 1,
            dr: -1,
            d1: 1,
            d2: -1,
            d3: 1,
            d4: -1
        })

    // NOTE:
    // QGroundControl's QML environment does not always register QUdpSocket as an available QML type.
    // To avoid startup failures, this file does not perform UDP receive/send directly in QML.
    // UDP receive/send is bridged through the C++ VideoManager and exposed through QML invokables/properties.

    readonly property real _refW: {
        if (_layout.referenceWidth > 0) {
            return _layout.referenceWidth
        }
        var vs = QGroundControl.videoManager.videoSize
        return vs.width > 0 ? vs.width : 1920
    }

    readonly property real _refH: {
        if (_layout.referenceHeight > 0) {
            return _layout.referenceHeight
        }
        var vs = QGroundControl.videoManager.videoSize
        return vs.height > 0 ? vs.height : 1080
    }

    readonly property real _uniformScale: (videoContentW > 0 && videoContentH > 0 && _refW > 0 && _refH > 0)
        ? Math.min(videoContentW / _refW, videoContentH / _refH) : 1

    // When videoContentW/H are temporarily 0 during initialization, avoid pushing the overlay far off-screen.
    readonly property real _innerX: (videoContentW > 0)
        ? (videoContentW - _refW * _uniformScale) / 2
        : 0
    readonly property real _innerY: (videoContentH > 0)
        ? (videoContentH - _refH * _uniformScale) / 2
        : 0

    function _reloadLayout() {
        try {
            var text = ""
            var hasLoader = QGroundControl.videoManager && !!QGroundControl.videoManager.loadVideoTelemetryOverlayLayout
            if (QGroundControl.videoManager.loadVideoTelemetryOverlayLayout) {
                text = QGroundControl.videoManager.loadVideoTelemetryOverlayLayout()
            }
            if (!text || text.trim().length === 0) {
                text = "{\"version\":1,\"referenceWidth\":1920,\"referenceHeight\":1080,\"items\":[]}"
            }
            var o = JSON.parse(text)
            _layout = o
            _items = o.items || []
            if (_items.length === 0) {
                console.warn("VideoTelemetryOverlay: layout items empty",
                             "hasLoader=" + hasLoader,
                             "textLen=" + (text ? text.length : 0))
            }
        } catch (e) {
            console.warn("VideoTelemetryOverlay: invalid layout JSON", e)
            _layout = { version: 1, referenceWidth: 1920, referenceHeight: 1080, items: [] }
            _items = []
        }
    }

    function _battery0(vehicle) {
        if (!vehicle || !vehicle.batteries || vehicle.batteries.count < 1) {
            return null
        }
        return vehicle.batteries.get(0)
    }

    function _formatLine(template, labelText, valueText) {
        return template.replace("{label}", labelText).replace("{value}", valueText)
    }

    function _escapeHtml(s) {
        return String(s)
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/\"/g, "&quot;")
            .replace(/'/g, "&#39;")
    }

    function _styleUnits(text) {
        // Make units 20% smaller than numbers, only for simple "number+unit" values.
        // Examples styled: "16.0m/s", "120.0m", "0.9m", "75°"
        // Examples NOT styled: "22.5V 50A", "12.1km →23", "FM 95%"
        var s = String(text)
        var m = s.match(/^([+-]?\d+(?:\.\d+)?)([a-zA-Z°%\/]+)$/)
        if (!m) {
            return _escapeHtml(s)
        }
        var num = _escapeHtml(m[1])
        var unit = _escapeHtml(m[2])
        return num + "<span style=\"font-size:80%\">" + unit + "</span>"
    }

    function _fmt1(v) {
        return Number(v).toFixed(1)
    }

    function _updateLinear(v, minV, maxV, step, dir) {
        var nv = v + step * dir
        var nd = dir
        if (nv > maxV) {
            nv = maxV
            nd = -1
        } else if (nv < minV) {
            nv = minV
            nd = 1
        }
        return { value: nv, dir: nd }
    }

    function _formatFlightTime(sec) {
        var s = Math.max(0, Math.floor(sec))
        var h = Math.floor(s / 3600)
        var m = Math.floor((s % 3600) / 60)
        var r = s % 60
        function pad2(n) { return (n < 10 ? "0" : "") + n }
        return pad2(h) + ":" + pad2(m) + ":" + pad2(r)
    }

    function _consumeLatestOnlyDigitalJson(jsonStr) {
        try {
            if (!jsonStr || jsonStr.length === 0) {
                return
            }
            if (jsonStr === _onlyDigitalLastJsonApplied) {
                return
            }
            _onlyDigitalLastJsonApplied = jsonStr
            if (_udpRxLogJsonEnabled) {
                console.warn("OnlyDigital UDP RX JSON:", jsonStr)
            }

            var obj = JSON.parse(jsonStr)
            var updated = _applyOnlyDigitalTelemetry(obj)
            if (updated) {
                _telemetryCacheValid = true
                _onlyDigitalEverReceived = true
            }
        } catch (e) {
            console.warn("OnlyDigital UDP RX poll failed:", e)
        }
    }

    // Poll fallback path (kept for compatibility); primary path is signal-driven consumption.
    function _pollLocal5601Telemetry() {
        try {
            var vm = QGroundControl && QGroundControl.videoManager ? QGroundControl.videoManager : null
            if (!vm || vm.onlyDigitalLatestJson === undefined) {
                return
            }
            _consumeLatestOnlyDigitalJson(vm.onlyDigitalLatestJson)
        } catch (e) {
            console.warn("OnlyDigital UDP RX poll failed:", e)
        }
    }

    function _clamp(v, minV, maxV) {
        var n = Number(v)
        if (isNaN(n)) {
            return minV
        }
        return Math.max(minV, Math.min(maxV, n))
    }

    // Build OnlyDigital JSON payload from simulated state.
    // Field names follow doc/20260330_OnlyDigital_JSON_telemetry_spec.plan.md.
    function _buildOnlyDigitalJson(s, leftMode, scSlot, hitState, aiStatus) {
        var wpIndexInt = Math.round(s.wpIndex)
        var wpDistanceM = _clamp(s.wpDist, 0.0, 100000.0) * 1000.0 // km -> m
        var wpDistanceDm = Math.round(wpDistanceM * 10.0)
        var totalArmTimeMs = Math.round(Math.max(0, s.flightSec) * 1000.0)

        function _sbValueFromLeftMode(m) {
            if (m === "HOLD") { return 1 }
            if (m === "LUN1") { return 2 }
            return 3 // LUN2
        }

        return {
            gs: Number(_clamp(s.gs, 0.0, 1000.0).toFixed(1)),
            alt: Number(_clamp(s.alt, -1000.0, 100000.0).toFixed(1)),
            hdg: Number(_wrap360(s.heading).toFixed(1)),
            gsi: Math.round(_clamp(s.gs, 0.0, 1000.0)),
            ali: Math.round(_clamp(s.alt, -1000.0, 100000.0)),
            bat: Math.round(_clamp(s.batteryPct, 0.0, 100.0)),
            bv: Number(_clamp(s.volt, 0.0, 1000.0).toFixed(1)),
            ba: Number(_clamp(s.amp, 0.0, 10000.0).toFixed(1)),
            sat: Math.round(_clamp(s.gpsCount, 0.0, 255.0)),
            acc: Number(_clamp(s.gpsAcc, 0.0, 999.9).toFixed(1)),
            armMs: totalArmTimeMs,
            wp: wpIndexInt,
            wpDm: wpDistanceDm,
            rssi: Math.round(_clamp(s.rcFm, 0.0, 100.0)),
            sb: _sbValueFromLeftMode(leftMode),
            sc: Math.round(_clamp(scSlot, 1, 3)),
            hit: hitState,
            ai: aiStatus,
            // Simulated target rectangles for local loopback testing.
            pt: [812, 436, 96, 72],
            st: [1020, 458, 88, 66],
            cc: [960, 540]
        }
    }

    function _udpTxOnlyDigital(jsonObjOrStr) {
        if (!_udpTxEnabled) {
            return
        }
        var jsonStr = (typeof jsonObjOrStr === "string") ? jsonObjOrStr : JSON.stringify(jsonObjOrStr)
        // The QML side does not depend directly on QUdpSocket, avoiding startup failures if the type is not registered.
        // UDP transmission is handled by the VideoManager C++ bridge through sendOnlyDigitalJson.
        var pkt = _udpTxPktCounter + 1
        try {
            if (QGroundControl.videoManager && QGroundControl.videoManager.sendOnlyDigitalJson) {
                QGroundControl.videoManager.sendOnlyDigitalJson(jsonStr)
            } else {
                // Fallback path: keep the packet available for debugging if needed.
                // Send logging is disabled as requested.
            }
        } catch (e) {
            console.warn("OnlyDigital UDP TX invoke failed:", e)
        }

        _udpTxPktCounter += 1
    }

    function _udpIsFresh() {
        if (_udpLastAppliedTimestampUnixMs <= 0) {
            return false
        }
        var age = Date.now() - _udpLastAppliedTimestampUnixMs
        return age >= 0 && age <= _udpFreshWindowMs
    }

    // Map OnlyDigital JSON to existing _telemetryCache keys used by the QML OSD.
    function _applyOnlyDigitalTelemetry(obj) {
        if (!obj) {
            return false
        }
        try {
            _udpLastAppliedTimestampUnixMs = Date.now()

            var gs = Number(obj.gs)
            if (!isFinite(gs)) {
                gs = _simState.gs
            }

            var alt = Number(obj.alt)
            if (!isFinite(alt)) {
                alt = _simState.alt
            }

            var headingDeg = Number(obj.hdg)
            if (!isFinite(headingDeg)) {
                headingDeg = _simState.heading
            }
            headingDeg = _wrap360(headingDeg)

            var batteryRemaining = Number(obj.bat)
            if (!isFinite(batteryRemaining)) {
                batteryRemaining = _simState.batteryPct
            }
            batteryRemaining = Math.round(_clamp(batteryRemaining, 0.0, 100.0))

            var volt = Number(obj.bv)
            var amp = Number(obj.ba)

            var batteryVoltageCurrentStr = "--V --A"
            if (isFinite(volt) && isFinite(amp)) {
                batteryVoltageCurrentStr = _fmt1(volt) + "V " + _fmt1(amp) + "A"
            }

            var gpsCountVal = Number(obj.sat)
            if (!isFinite(gpsCountVal)) {
                gpsCountVal = _simState.gpsCount
            }
            var gpsCountInt = Math.round(gpsCountVal)

            var gpsAccVal = Number(obj.acc)
            if (!isFinite(gpsAccVal)) {
                gpsAccVal = _simState.gpsAcc
            }
            var gpsAccuracyStr = _fmt1(gpsAccVal) + "m"

            var rssiVal = Number(obj.rssi)
            var rcFmPercentStr = (_telemetryCache && _telemetryCache.rcFmPercent !== undefined) ? _telemetryCache.rcFmPercent : "FM --db"
            if (isFinite(rssiVal)) {
                rcFmPercentStr = "FM " + String(rssiVal) + "db"
            }

            var totalArmTimeMs = Number(obj.armMs)
            if (!isFinite(totalArmTimeMs)) {
                totalArmTimeMs = 0
            }
            var flightTimeStr = _formatFlightTime(totalArmTimeMs / 1000.0)

            var wpIndexVal = Number(obj.wp)
            if (!isFinite(wpIndexVal)) {
                wpIndexVal = _simState.wpIndex
            }
            var wpIndexInt = Math.round(wpIndexVal)

            var wpDistDm = Number(obj.wpDm)
            if (!isFinite(wpDistDm)) {
                wpDistDm = _simState.wpDist * 1000.0 * 10.0
            }
            var wpDistM = wpDistDm / 10.0
            var distanceDisplayStr = ""
            if (wpDistM < 1000.0) {
                distanceDisplayStr = String(Math.round(wpDistM)) + "m"
            } else {
                distanceDisplayStr = (wpDistM / 1000.0).toFixed(1) + "km"
            }

            var waypointDistanceAndIndexStr = distanceDisplayStr + " →" + String(wpIndexInt)
            var distanceToNextWPStr = distanceDisplayStr

            var sbValue = Number(obj.sb)
            var scValue = Number(obj.sc)

            var leftModeStr = "HOLD"
            if (isFinite(sbValue)) {
                if (sbValue === 1) { leftModeStr = "HOLD" }
                else if (sbValue === 2) { leftModeStr = "LUN1" }
                else if (sbValue === 3) { leftModeStr = "LUN2" }
            }

            var rightModeMap = [ "ALTH", "LOIT", "RTL" ]
            var rightModeStr = "LOIT"

            var scSlot = 2
            if (isFinite(scValue)) {
                scSlot = Math.round(_clamp(scValue, 1, 3))
            }
            var rightModeSlotStr = String(scSlot)
            rightModeStr = rightModeMap[scSlot - 1]

            var fmodeRaw = (obj.fmode !== undefined && obj.fmode !== null) ? String(obj.fmode).trim().toUpperCase() : ""
            if (fmodeRaw.length > 0) {
                rightModeStr = fmodeRaw
            }

            var hitStateVal = Number(obj.hit)
            if (!isFinite(hitStateVal)) {
                hitStateVal = 0
            }
            _hitStateValue = Math.round(_clamp(hitStateVal, 0, 2))
            var lockReadyStr = hitStateVal >= 1 ? "1" : "0"
            var lockEngagedStr = hitStateVal >= 2 ? "1" : "0"

            var aiStatusVal = Number(obj.ai)
            if (!isFinite(aiStatusVal)) {
                aiStatusVal = 0
            }
            _aiMode = (aiStatusVal === 1)
            var aiEnabledStr = aiStatusVal >= 1 ? "1" : "0"

            var cc = obj.cc
            var ccX = NaN
            var ccY = NaN
            if (cc && cc.length !== undefined && cc.length >= 2) {
                ccX = Number(cc[0])
                ccY = Number(cc[1])
            }
            _centerCrossValid = isFinite(ccX) && isFinite(ccY)
            if (_centerCrossValid) {
                _centerCrossX = ccX
                _centerCrossY = ccY
            }

            var pt = obj.pt
            var ptX = NaN
            var ptY = NaN
            var ptW = NaN
            var ptH = NaN
            if (pt && pt.length !== undefined && pt.length >= 4) {
                ptX = Number(pt[0])
                ptY = Number(pt[1])
                ptW = Number(pt[2])
                ptH = Number(pt[3])
            }
            _primaryTargetValid = isFinite(ptX) && isFinite(ptY) && isFinite(ptW) && isFinite(ptH) && ptW > 0 && ptH > 0
            if (_primaryTargetValid) {
                _primaryTargetX = ptX
                _primaryTargetY = ptY
                _primaryTargetW = ptW
                _primaryTargetH = ptH
            }

            var st = obj.st
            var stX = NaN
            var stY = NaN
            var stW = NaN
            var stH = NaN
            if (st && st.length !== undefined && st.length >= 4) {
                stX = Number(st[0])
                stY = Number(st[1])
                stW = Number(st[2])
                stH = Number(st[3])
            }
            _secondaryTargetValid = isFinite(stX) && isFinite(stY) && isFinite(stW) && isFinite(stH) && stW > 0 && stH > 0
            if (_secondaryTargetValid) {
                _secondaryTargetX = stX
                _secondaryTargetY = stY
                _secondaryTargetW = stW
                _secondaryTargetH = stH
            }

            var tcr = obj.tcr
            var tcrX = NaN
            var tcrY = NaN
            var tcrW = NaN
            var tcrH = NaN
            if (tcr && tcr.length !== undefined && tcr.length >= 4) {
                tcrX = Number(tcr[0])
                tcrY = Number(tcr[1])
                tcrW = Number(tcr[2])
                tcrH = Number(tcr[3])
            }
            _tcrValid = isFinite(tcrX) && isFinite(tcrY) && isFinite(tcrW) && isFinite(tcrH) && tcrW > 0 && tcrH > 0
            if (_tcrValid) {
                _tcrX = tcrX
                _tcrY = tcrY
                _tcrW = tcrW
                _tcrH = tcrH
            }

            var skel = obj.skelRangeRt
            var skelX = NaN
            var skelY = NaN
            var skelW = NaN
            var skelH = NaN
            if (skel && skel.length !== undefined && skel.length >= 4) {
                skelX = Number(skel[0])
                skelY = Number(skel[1])
                skelW = Number(skel[2])
                skelH = Number(skel[3])
            }
            _skelRangeValid = isFinite(skelX) && isFinite(skelY) && isFinite(skelW) && isFinite(skelH) && skelW > 0 && skelH > 0
            if (_skelRangeValid) {
                _skelRangeX = skelX
                _skelRangeY = skelY
                _skelRangeW = skelW
                _skelRangeH = skelH
            }

            var aiRtList = obj.aiRt
            var rects = []
            if (aiRtList && aiRtList.length !== undefined) {
                for (var i = 0; i < aiRtList.length; i++) {
                    var r = aiRtList[i]
                    if (!r || r.length === undefined || r.length < 4) {
                        continue
                    }
                    var rx = Number(r[0])
                    var ry = Number(r[1])
                    var rw = Number(r[2])
                    var rh = Number(r[3])
                    if (!isFinite(rx) || !isFinite(ry) || !isFinite(rw) || !isFinite(rh) || rw <= 0 || rh <= 0) {
                        continue
                    }
                    rects.push({ x: rx, y: ry, w: rw, h: rh })
                }
            }
            _aiRtRects = rects

            // zoomFactor / videoRotateDeg are currently not provided by JSON.
            // Keep fixed defaults for OSD display.
            var zoomFactorStr = _defaultZoomFactorText
            var videoRotateDegStr = _defaultVideoRotateDegText

            _telemetryCache = {
                groundSpeed: _fmt1(gs) + "m/s",
                altitudeRelative: _fmt1(alt) + "m",
                batteryPercent: String(Math.round(batteryRemaining)) + "%",
                batteryVoltageCurrent: batteryVoltageCurrentStr,
                gpsCount: String(gpsCountInt),
                gpsAccuracy: gpsAccuracyStr,
                linkTransport: "FIBER",
                rcFmPercent: rcFmPercentStr,
                flightTime: flightTimeStr,
                missionItemIndex: String(wpIndexInt),
                distanceToNextWP: distanceToNextWPStr,
                waypointDistanceAndIndex: waypointDistanceAndIndexStr,
                heading: _fmt1(headingDeg),
                groundSpeedTape: _fmt1(gs),

                leftMode: leftModeStr,
                rightMode: rightModeStr,
                rightModeSlot: rightModeSlotStr,
                lockText: "SEEKR",
                vehicleIndex: "01",
                aiText: "AI",
                lockReady: lockReadyStr,
                lockEngaged: lockEngagedStr,
                aiEnabled: aiEnabledStr,
                zoomFactor: zoomFactorStr,
                videoRotateDeg: videoRotateDegStr
            }

            return true
        } catch (e) {
            console.warn("OnlyDigital UDP RX: apply failed", e)
            return false
        }
    }

    function _updateSimulatedTelemetryCache() {
        var s = _simState

        var r1 = _updateLinear(s.gs, 0.0, 100.0, 0.3, s.d1)
        s.gs = r1.value; s.d1 = r1.dir

        var r2 = _updateLinear(s.alt, 0.0, 1000.0, 2.5, s.d2)
        s.alt = r2.value; s.d2 = r2.dir

        var r3 = _updateLinear(s.batteryPct, 0.0, 100.0, 0.2, s.d3)
        s.batteryPct = r3.value; s.d3 = r3.dir

        var r4 = _updateLinear(s.volt, 18.0, 25.2, 0.06, s.d4)
        s.volt = r4.value; s.d4 = r4.dir

        var r5 = _updateLinear(s.amp, 0.0, 80.0, 0.4, -s.d4)
        s.amp = r5.value

        var r6 = _updateLinear(s.gpsCount, 5.0, 30.0, 0.1, s.d1)
        s.gpsCount = r6.value

        var r7 = _updateLinear(s.gpsAcc, 0.3, 3.5, 0.03, s.d2)
        s.gpsAcc = r7.value

        var r8 = _updateLinear(s.rcFm, 30.0, 100.0, 0.5, s.d3)
        s.rcFm = r8.value

        var r9 = _updateLinear(s.wpDist, 0.0, 25.0, 0.08, -s.d1)
        s.wpDist = r9.value

        var r10 = _updateLinear(s.wpIndex, 0.0, 100.0, 0.05, s.d1)
        s.wpIndex = r10.value

        var wanderMax = 0.1
        var delta = (Math.random() * 2 - 1) * wanderMax
        s.heading = s.heading + delta
        s.heading = ((s.heading % 360) + 360) % 360

        s.flightSec += 0.05
        var phase = Math.floor(s.flightSec) % 9

        _simState = s
        var leftMode = (phase < 3) ? "HOLD" : ((phase < 6) ? "LUN1" : "LUN2")
        var scSlot = (phase % 3) + 1
        var lockReady = phase >= 2
        var lockEngaged = phase >= 4
        var aiEnabled = phase >= 6

        var rZ = _updateLinear(s.zoom, 0.1, 4.0, 0.04, s.dz)
        s.zoom = rZ.value; s.dz = rZ.dir

        var rRot = _updateLinear(s.videoRot, 0.0, 15.0, 0.07, s.dr)
        s.videoRot = rRot.value; s.dr = rRot.dir

        // Keep last valid UDP values on screen even when packets jitter or pause briefly.
        // Avoid transient fallback to defaults (which can look like sudden zeros).

        // UDP TX: OnlyDigital JSON from simulated state.
        // This enables external programs to consume the same data stream.
        var hitState = lockEngaged ? 2 : (lockReady ? 1 : 0)
        var aiStatus = aiEnabled ? 1 : 0
        var onlyDigitalJson = _buildOnlyDigitalJson(s, leftMode, scSlot, hitState, aiStatus)
        _udpTxOnlyDigital(onlyDigitalJson)
    }

    function _numericText(text) {
        var s = String(text)
        var m = s.match(/([+-]?\d+(?:\.\d+)?)/)
        if (!m) {
            return s
        }
        return m[1]
    }

    function _wrap360(v) {
        var r = v % 360
        if (r < 0) {
            r += 360
        }
        return r
    }

    function _headingTickLabel(v, tickStep) {
        var step = (tickStep !== undefined && !isNaN(tickStep) && tickStep > 0) ? tickStep : 5
        var rounded = Math.round(_wrap360(v) / step) * step
        rounded = rounded % 360
        if (rounded === 0) {
            return "N"
        }
        return String(rounded)
    }

    /// Read nested panelLayout section (JSON). Missing keys use defaults.
    function _panelLayoutNum(panelLayout, section, key, defaultValue) {
        try {
            if (!panelLayout || !section || !key) {
                return defaultValue
            }
            var sec = panelLayout[section]
            if (!sec || sec[key] === undefined) {
                return defaultValue
            }
            var n = Number(sec[key])
            return isNaN(n) ? defaultValue : n
        } catch (e) {
            return defaultValue
        }
    }

    function _leadingPanelModeLabels(cfg, side) {
        if (side === "right") {
            return []
        }
        try {
            if (cfg && cfg.panelLayout && cfg.panelLayout.leftModes) {
                var sec = cfg.panelLayout.leftModes
                if (sec && sec.labels && sec.labels.length) {
                    return sec.labels
                }
            }
        } catch (e) {
        }
        return [ "HOLD", "LUN1", "LUN2" ]
    }

    function _lpZoomMin(cfg) {
        return _panelLayoutNum(cfg && cfg.panelLayout ? cfg.panelLayout : {}, "bottomBar", "zoomMin", 0.1)
    }

    function _lpZoomMax(cfg) {
        return _panelLayoutNum(cfg && cfg.panelLayout ? cfg.panelLayout : {}, "bottomBar", "zoomMax", 4.0)
    }

    function _lpVideoRotateMaxDeg(cfg) {
        return _panelLayoutNum(cfg && cfg.panelLayout ? cfg.panelLayout : {}, "bottomBar", "videoRotateMaxDeg", 15.0)
    }

    function _parseZoomFactorNorm(text, cfg) {
        var zmin = _lpZoomMin(cfg)
        var zmax = _lpZoomMax(cfg)
        var z = parseFloat(_numericText(String(text)))
        if (isNaN(z)) {
            z = (zmin + zmax) * 0.5
        }
        return Math.max(zmin, Math.min(zmax, z))
    }

    function _parseVideoRotateDegNorm(text, cfg) {
        var rmax = _lpVideoRotateMaxDeg(cfg)
        var r = parseFloat(_numericText(String(text)))
        if (isNaN(r)) {
            r = 0
        }
        return Math.max(0, Math.min(rmax, r))
    }

    function telemetryValue(id) {
        if (_localTelemetryEnabled && _telemetryCacheValid && _telemetryCache[id] !== undefined) {
            return _telemetryCache[id]
        }
        var v = _vehicle
        var b = v ? _battery0(v) : null
        switch (id) {
        case "groundSpeed":
            if (v) {
                if (isNaN(v.groundSpeed.value)) {
                    return "--"
                }
                // Strip space between value and unit (e.g. "16.0 m/s" -> "16.0m/s")
                return v.groundSpeed.valueString.replace(/\s*m\/s\b/gi, "m/s")
            }
            return _mock.groundSpeed
        case "altitudeRelative":
            if (v) {
                if (isNaN(v.altitudeRelative.value)) {
                    return "--"
                }
                // Strip space between value and unit (e.g. "120.0 m" -> "120.0m")
                return v.altitudeRelative.valueString.replace(/\s*m\b/gi, "m")
            }
            return _mock.altitudeRelative
        case "batteryPercent":
            if (b) {
                if (isNaN(b.percentRemaining.value)) {
                    return "--"
                }
                return String(Math.round(b.percentRemaining.value)) + "%"
            }
            return _mock.batteryPercent
        case "batteryVoltageCurrent":
            if (b) {
                var volt = isNaN(b.voltage.value) ? "--" : b.voltage.valueString
                var amp = isNaN(b.current.value) ? "--" : b.current.valueString
                return volt + " " + amp
            }
            return _mock.batteryVoltageCurrent
        case "gpsCount":
            if (v) {
                return v.gps.count.valueString
            }
            return _mock.gpsCount
        case "gpsAccuracy":
            if (v) {
                if (isNaN(v.gps.hdop.value)) {
                    return "--"
                }
                // Some QGC Facts may include a space between number and unit (e.g. "0.9 m").
                // Strip that space for better readability (e.g. "0.9m").
                var s = v.gps.hdop.valueString
                return s.replace(/\s*m\b/gi, "m")
            }
            return _mock.gpsAccuracy
        case "linkTransport":
            if (v) {
                if (QGroundControl.videoManager.telemetryLinkTransportLabel) {
                    return QGroundControl.videoManager.telemetryLinkTransportLabel(v)
                }
                return "FIBER"
            }
            return _mock.linkTransport
        case "rcFmPercent":
            if (v) {
                var r = v.rcRSSI
                if (r === undefined || r >= 255) {
                    return "--"
                }
                return "FM " + r + "%"
            }
            return _mock.rcFmPercent
        case "flightTime":
            if (v) {
                return v.flightTime.valueString
            }
            return _mock.flightTime
        case "missionItemIndex":
            if (v) {
                return v.missionItemIndex.valueString
            }
            return "23"
        case "distanceToNextWP":
            if (v) {
                if (isNaN(v.distanceToNextWP.value)) {
                    return "--"
                }
                // Some distance Fact value strings may contain a space between number and unit (e.g. "12.1 km").
                // Strip that space for readability (e.g. "12.1km").
                return v.distanceToNextWP.valueString.replace(/\s*km\b/i, "km")
            }
            return "12.1 km"
        case "waypointDistanceAndIndex":
            if (v) {
                var d = isNaN(v.distanceToNextWP.value) ? "--" : v.distanceToNextWP.valueString
                d = (d !== "--") ? d.replace(/\s*km\b/i, "km") : d
                var idx = v.missionItemIndex.valueString
                // Ensure no space between arrow and next waypoint index (e.g. "12.1km →23")
                return d + " →" + idx
            }
            return _mock.waypointDistanceAndIndex
        case "heading":
            if (v) {
                if (isNaN(v.heading.value)) {
                    return "--"
                }
                return v.heading.valueString
            }
            return _mock.heading
        case "groundSpeedTape":
            return "23.5"
        case "leftMode":
            return "HOLD"
        case "rightMode":
            return "LOIT"
        case "rightModeSlot":
            return "1"
        case "lockText":
            return "SEEKR"
        case "vehicleIndex":
            return "01"
        case "aiText":
            return "AI"
        case "lockReady":
            return "1"
        case "lockEngaged":
            return "0"
        case "aiEnabled":
            return "0"
        case "zoomFactor":
            return _defaultZoomFactorText
        case "videoRotateDeg":
            return _defaultVideoRotateDegText
        default:
            return ""
        }
    }

    Component.onCompleted: _reloadLayout()

    Connections {
        target: QGroundControl.videoManager
        function onOnlyDigitalLatestJsonChanged() {
            root._consumeLatestOnlyDigitalJson(QGroundControl.videoManager.onlyDigitalLatestJson)
        }
    }

    Timer {
        // Simulation evolution and loopback TX are opt-in only.
        // Keep disabled during normal real UDP OSD receive.
        interval: 30
        repeat: true
        running: root._localTelemetryEnabled && root._udpTxEnabled
        onTriggered: root._updateSimulatedTelemetryCache()
    }

    Item {
        id: videoFrame
        x: root.videoContentX
        y: root.videoContentY
        width: root.videoContentW
        height: root.videoContentH
        clip: false

        Repeater {
            model: root._items.length

            delegate: Item {
                id: osdBlock
                z: 100
                // Hide everything until the first valid OnlyDigital UDP packet is applied.
                visible: root._onlyDigitalEverReceived
                property var cfg: root._items[index]
                property var lineList: (cfg && cfg.lines) ? cfg.lines : []
                property string valueText: cfg && cfg.id ? root.telemetryValue(cfg.id) : ""
                property string labelText: (cfg && cfg.label !== undefined) ? cfg.label : ""
                property bool alignRight: cfg && cfg.align === "right"
                property bool isSpeedTape: cfg && cfg.style === "speedTape"
                property bool isLeadingPanel: cfg && cfg.style === "leadingPanel"
                property bool tapeMirror: cfg && cfg.mirror === true
                property real blockWidth: (cfg && cfg.widthVideoPx !== undefined ? cfg.widthVideoPx : 0) * root._uniformScale
                property real iconOpacity: (cfg && cfg.iconOpacity !== undefined ? cfg.iconOpacity : 1)
                property real tapeHeight: ((cfg && cfg.tapeHeightVideoPx !== undefined) ? cfg.tapeHeightVideoPx : 250) * root._uniformScale
                property real tapeLineWidth: ((cfg && cfg.tapeLineWidthVideoPx !== undefined) ? cfg.tapeLineWidthVideoPx : 4) * root._uniformScale
                property real tapeMarkerSize: ((cfg && cfg.tapeMarkerSizeVideoPx !== undefined) ? cfg.tapeMarkerSizeVideoPx : 26) * root._uniformScale
                property real tapeLabelGap: ((cfg && cfg.tapeLabelGapVideoPx !== undefined) ? cfg.tapeLabelGapVideoPx : 10) * root._uniformScale
                property real tapeAxisX: ((cfg && cfg.tapeAxisXVideoPx !== undefined) ? cfg.tapeAxisXVideoPx : 0) * root._uniformScale
                property real tapeAxisLineX: tapeMirror
                                             ? (tapeBlockWidth - tapeAxisX - tapeLineWidth)
                                             : tapeAxisX
                property string tapeTopText: (cfg && cfg.topValue !== undefined) ? String(cfg.topValue) : "100"
                property string tapeBottomText: (cfg && cfg.bottomValue !== undefined) ? String(cfg.bottomValue) : "0"
                property string tapeRightText: (cfg && cfg.rightValueId !== undefined)
                                               ? root.telemetryValue(cfg.rightValueId)
                                               : ((cfg && cfg.rightValue !== undefined) ? String(cfg.rightValue) : root.telemetryValue("missionItemIndex"))
                property bool tapeRightNumericOnly: cfg && cfg.rightValueNumericOnly === true
                property real tapeTopNumber: parseFloat(tapeTopText)
                property real tapeBottomNumber: parseFloat(tapeBottomText)
                property real tapeRightNumber: parseFloat(root._numericText(tapeRightText))
                property real markerRatio: {
                    if (isNaN(tapeTopNumber) || isNaN(tapeBottomNumber) || isNaN(tapeRightNumber)) {
                        return 0.5
                    }
                    var span = tapeTopNumber - tapeBottomNumber
                    if (span === 0) {
                        return 0.5
                    }
                    var r = (tapeRightNumber - tapeBottomNumber) / span
                    return Math.max(0, Math.min(1, r))
                }
                property real tapeFontPx: (cfg && cfg.fontSizeVideoPx !== undefined ? cfg.fontSizeVideoPx : 18) * root._uniformScale
                property real tapeBlockWidth: ((cfg && cfg.blockWidthVideoPx !== undefined) ? cfg.blockWidthVideoPx : 170) * root._uniformScale
                property real panelWidth: ((cfg && cfg.panelWidthVideoPx !== undefined) ? cfg.panelWidthVideoPx : 760) * root._uniformScale
                property real panelHeight: ((cfg && cfg.panelHeightVideoPx !== undefined) ? cfg.panelHeightVideoPx : 210) * root._uniformScale
                property string leftModeText: root.telemetryValue("leftMode")
                property string rightModeText: root.telemetryValue("rightMode")
                property int rightModeSlotIndex: {
                    var s = parseInt(root.telemetryValue("rightModeSlot"), 10)
                    if (isNaN(s)) {
                        return 1
                    }
                    if (s < 1) {
                        return 0
                    }
                    if (s > 3) {
                        return 2
                    }
                    return s - 1
                }
                property string lockText: root.telemetryValue("lockText")
                property string vehicleIndexText: root.telemetryValue("vehicleIndex")
                property string aiText: root.telemetryValue("aiText")
                property bool lockReady: root.telemetryValue("lockReady") === "1"
                property bool lockEngaged: root.telemetryValue("lockEngaged") === "1"
                property bool aiEnabled: root.telemetryValue("aiEnabled") === "1"
                property real lpZoomMin: root._lpZoomMin(cfg)
                property real lpZoomMax: root._lpZoomMax(cfg)
                property real lpRotateMaxDeg: root._lpVideoRotateMaxDeg(cfg)
                property real zoomValueNorm: root._parseZoomFactorNorm(root.telemetryValue("zoomFactor"), cfg)
                property string zoomDisplayText: zoomValueNorm.toFixed(1) + "X"
                property string rotateText: root._parseVideoRotateDegNorm(root.telemetryValue("videoRotateDeg"), cfg).toFixed(1) + "°"
                property real headingDeg: parseFloat(root._numericText(root.telemetryValue(cfg && cfg.headingValueId !== undefined ? cfg.headingValueId : "heading")))

                x: root._innerX
                   + (cfg.x !== undefined ? cfg.x : 0) * root._uniformScale
                   - (alignRight ? blockWidth : 0)
                y: root._innerY + (cfg.y !== undefined ? cfg.y : 0) * root._uniformScale
                width: isLeadingPanel ? panelWidth : (isSpeedTape ? tapeBlockWidth : (alignRight ? blockWidth : row.implicitWidth))
                height: isLeadingPanel ? panelHeight : (isSpeedTape ? tapeHeight : row.implicitHeight)

                Item {
                    id: speedTape
                    visible: osdBlock.isSpeedTape
                    anchors.left: parent.left
                    anchors.top: parent.top
                    width: osdBlock.tapeBlockWidth
                    height: osdBlock.tapeHeight

                    Rectangle {
                        x: osdBlock.tapeAxisLineX
                        y: 0
                        width: Math.max(1, osdBlock.tapeLineWidth)
                        height: parent.height
                        color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                    }

                    OverlayLabel {
                        id: topLabel
                        text: osdBlock.tapeTopText
                        color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                        font.pixelSize: osdBlock.tapeFontPx * 0.6
                        font.family: ScreenTools.fixedFontFamily
                        font.bold: false
                        x: osdBlock.tapeAxisLineX + (osdBlock.tapeLineWidth * 0.5) - (implicitWidth * 0.5)
                        y: -osdBlock.tapeFontPx * 0.68
                    }

                    Canvas {
                        id: markerTriangle
                        width: osdBlock.tapeMarkerSize
                        height: osdBlock.tapeMarkerSize
                        x: osdBlock.tapeMirror
                           ? (osdBlock.tapeAxisLineX - width)
                           : (osdBlock.tapeAxisLineX + osdBlock.tapeLineWidth)
                        y: (1 - osdBlock.markerRatio) * (parent.height - height)
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            var c = osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                            ctx.fillStyle = c
                            ctx.beginPath()
                            if (osdBlock.tapeMirror) {
                                // Mirror mode: arrow points right toward the axis line.
                                ctx.moveTo(0, 0)
                                ctx.lineTo(0, height)
                                ctx.lineTo(width, height / 2)
                            } else {
                                // Default mode: arrow points left toward the axis line.
                                ctx.moveTo(width, 0)
                                ctx.lineTo(width, height)
                                ctx.lineTo(0, height / 2)
                            }
                            ctx.closePath()
                            ctx.fill()
                        }
                    }

                    OverlayLabel {
                        text: osdBlock.tapeRightNumericOnly ? root._numericText(osdBlock.tapeRightText) : osdBlock.tapeRightText
                        color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                        font.pixelSize: osdBlock.tapeFontPx
                        font.family: ScreenTools.fixedFontFamily
                        font.bold: false
                        anchors.left: osdBlock.tapeMirror ? undefined : markerTriangle.right
                        anchors.leftMargin: osdBlock.tapeMirror ? 0 : osdBlock.tapeLabelGap
                        anchors.right: osdBlock.tapeMirror ? markerTriangle.left : undefined
                        anchors.rightMargin: osdBlock.tapeMirror ? osdBlock.tapeLabelGap : 0
                        anchors.verticalCenter: markerTriangle.verticalCenter
                    }

                    OverlayLabel {
                        id: bottomValueLabel
                        text: osdBlock.tapeBottomText
                        color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                        font.pixelSize: osdBlock.tapeFontPx * 0.6
                        font.family: ScreenTools.fixedFontFamily
                        font.bold: false
                        x: osdBlock.tapeAxisLineX + (osdBlock.tapeLineWidth * 0.5) - (implicitWidth * 0.5)
                        y: parent.height - osdBlock.tapeFontPx * 0.05
                    }

                    OverlayLabel {
                        id: gsLabel
                        text: osdBlock.labelText
                        color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                        font.pixelSize: osdBlock.tapeFontPx
                        font.family: ScreenTools.fixedFontFamily
                        font.bold: false
                        x: osdBlock.tapeAxisLineX + (osdBlock.tapeLineWidth * 0.5) - (implicitWidth * 0.5)
                        y: parent.height + osdBlock.tapeFontPx * 0.52
                    }
                }

                Item {
                    id: leadingPanel
                    visible: osdBlock.isLeadingPanel
                    anchors.left: parent.left
                    anchors.top: parent.top
                    width: osdBlock.panelWidth
                    height: osdBlock.panelHeight

                    property var pl: (osdBlock.cfg && osdBlock.cfg.panelLayout) ? osdBlock.cfg.panelLayout : ({})

                    property color panelColor: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                    property real titleFont: osdBlock.tapeFontPx * root._panelLayoutNum(pl, "fonts", "titleScale", 0.85)
                    property real modeFont: osdBlock.tapeFontPx * root._panelLayoutNum(pl, "fonts", "modeScale", 0.80)
                    property real centerFont: osdBlock.tapeFontPx * root._panelLayoutNum(pl, "fonts", "centerScale", 1.40)
                    property real smallFont: osdBlock.tapeFontPx * root._panelLayoutNum(pl, "fonts", "smallScale", 0.90)
                    property real selectionBorderW: root._panelLayoutNum(pl, "selection", "borderWidthVideoPx", 2) * root._uniformScale

                    function modeSelected(mode, current) {
                        return mode === current
                    }

                    function panelFill(selected) {
                        return selected ? Qt.rgba(0, 1, 0, 0.35) : "transparent"
                    }

                    function panelBorderWidth(selected) {
                        return selected ? selectionBorderW : 0
                    }

                    Rectangle {
                        id: headingBox
                        x: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "headingTape", "xRatio", 0.18)
                        y: leadingPanel.height * root._panelLayoutNum(leadingPanel.pl, "headingTape", "yRatio", 0.04)
                        width: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "headingTape", "widthRatio", 0.64)
                        height: leadingPanel.height * root._panelLayoutNum(leadingPanel.pl, "headingTape", "heightRatio", 0.24)
                        color: "transparent"
                        border.color: leadingPanel.panelColor
                        border.width: root._panelLayoutNum(leadingPanel.pl, "headingTape", "borderWidthVideoPx", 2) * root._uniformScale
                        clip: false

                        Item {
                            id: headingTapeClip
                            anchors.fill: parent
                            clip: true
                            z: 0

                            Row {
                                id: headingTapeRow
                                spacing: 0
                                anchors.verticalCenter: parent.verticalCenter

                                readonly property real tickStep: root._panelLayoutNum(leadingPanel.pl, "headingTape", "tickStep", 5)
                                readonly property int tickSlots: Math.max(1, Math.round(360.0 / tickStep))
                                readonly property int repeatCycles: Math.max(2, Math.round(root._panelLayoutNum(leadingPanel.pl, "headingTape", "repeatCycles", 3)))
                                readonly property int visibleTickSlots: Math.max(3, Math.round(root._panelLayoutNum(leadingPanel.pl, "headingTape", "visibleTickCount", 5)))
                                readonly property real cellW: Math.max(
                                    root._panelLayoutNum(leadingPanel.pl, "headingTape", "tickSpacingVideoPx", 24) * root._uniformScale,
                                    headingTapeClip.width / visibleTickSlots
                                )
                                readonly property real tapeCycleW: tickSlots * cellW
                                readonly property real headingScrollDeg: {
                                    var h = osdBlock.headingDeg
                                    if (isNaN(h)) {
                                        h = 0
                                    }
                                    h = ((h % 360) + 360) % 360
                                    return h
                                }

                                x: headingTapeClip.width * 0.5 - (headingScrollDeg / 360.0) * tapeCycleW - tapeCycleW
                                height: parent.height

                                Repeater {
                                    model: headingTapeRow.tickSlots * headingTapeRow.repeatCycles
                                    delegate: Item {
                                        width: headingTapeRow.cellW
                                        height: headingTapeRow.height

                                        OverlayLabel {
                                            anchors.centerIn: parent
                                            text: root._headingTickLabel((index % headingTapeRow.tickSlots) * headingTapeRow.tickStep, headingTapeRow.tickStep)
                                            color: leadingPanel.panelColor
                                            font.pixelSize: leadingPanel.titleFont
                                            font.family: ScreenTools.fixedFontFamily
                                            font.bold: false
                                        }
                                    }
                                }
                            }
                        }

                        Canvas {
                            id: topArrow
                            z: 10
                            width: root._panelLayoutNum(leadingPanel.pl, "headingTape", "arrowWidthVideoPx", 22) * root._uniformScale
                            height: root._panelLayoutNum(leadingPanel.pl, "headingTape", "arrowHeightVideoPx", 14) * root._uniformScale
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: -height - root._panelLayoutNum(leadingPanel.pl, "headingTape", "arrowOffsetAboveVideoPx", 4) * root._uniformScale
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.fillStyle = leadingPanel.panelColor
                                ctx.beginPath()
                                ctx.moveTo(0, 0)
                                ctx.lineTo(width, 0)
                                ctx.lineTo(width / 2, height)
                                ctx.closePath()
                                ctx.fill()
                            }
                        }
                    }

                    Item {
                        id: centerStatusBand
                        x: headingBox.x
                        width: headingBox.width
                        y: leadingPanel.height * root._panelLayoutNum(leadingPanel.pl, "centerStatus", "yRatio", 0.43)
                        height: centerStatusRow.height

                        Row {
                            id: centerStatusRow
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.horizontalCenterOffset: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "centerStatus", "horizontalOffsetRatio", 0)
                            spacing: root._panelLayoutNum(leadingPanel.pl, "centerStatus", "spacingVideoPx", 18) * root._uniformScale

                            readonly property real badgePad: root._panelLayoutNum(leadingPanel.pl, "centerStatus", "badgePaddingVideoPx", 8) * root._uniformScale
                            readonly property real badgeW: Math.max(lockBadgeLabel.implicitWidth, aiBadgeLabel.implicitWidth) * 1.2 + 2 * badgePad
                            readonly property real badgeH: Math.max(lockBadgeLabel.implicitHeight, aiBadgeLabel.implicitHeight) + 2 * badgePad

                            Item {
                                width: centerStatusRow.badgeW
                                height: centerStatusRow.badgeH
                                transform: Translate {
                                    x: -8 * root._uniformScale
                                    y: -3 * root._uniformScale
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    color: osdBlock.lockEngaged ? Qt.rgba(0, 1, 0, 0.35) : "transparent"
                                    border.color: leadingPanel.panelColor
                                    border.width: osdBlock.lockEngaged ? leadingPanel.selectionBorderW : 0
                                    z: 0
                                }

                                OverlayLabel {
                                    id: lockBadgeLabel
                                    anchors.centerIn: parent
                                    text: osdBlock.lockText
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: osdBlock.lockEngaged ? "white" : (osdBlock.lockReady ? leadingPanel.panelColor : "#7f7f7f")
                                    font.pixelSize: leadingPanel.centerFont
                                    font.family: ScreenTools.fixedFontFamily
                                    font.bold: false
                                    z: 1
                                }
                            }

                            OverlayLabel {
                                text: osdBlock.vehicleIndexText
                                color: leadingPanel.panelColor
                                font.pixelSize: leadingPanel.centerFont
                                font.family: ScreenTools.fixedFontFamily
                                font.bold: false
                            }

                            Item {
                                width: centerStatusRow.badgeW
                                height: centerStatusRow.badgeH
                                transform: Translate {
                                    x: 8 * root._uniformScale
                                    y: -3 * root._uniformScale
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    color: osdBlock.aiEnabled ? Qt.rgba(0, 1, 0, 0.35) : "transparent"
                                    border.color: leadingPanel.panelColor
                                    border.width: osdBlock.aiEnabled ? leadingPanel.selectionBorderW : 0
                                    z: 0
                                }

                                OverlayLabel {
                                    id: aiBadgeLabel
                                    anchors.centerIn: parent
                                    text: osdBlock.aiText
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: osdBlock.aiEnabled ? "white" : leadingPanel.panelColor
                                    font.pixelSize: leadingPanel.centerFont
                                    font.family: ScreenTools.fixedFontFamily
                                    font.bold: false
                                    z: 1
                                }
                            }
                        }
                    }

                    Item {
                        id: bottomBarBand
                        x: headingBox.x
                        width: headingBox.width
                        y: leadingPanel.height * root._panelLayoutNum(leadingPanel.pl, "bottomBar", "yRatio", 0.80)
                        height: bottomBarRow.height

                        Row {
                            id: bottomBarRow
                            width: parent.width
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.horizontalCenterOffset: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "bottomBar", "horizontalOffsetRatio", 0)
                            spacing: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "spacingVideoPx", 20) * root._uniformScale

                            OverlayLabel {
                                id: zoomValueLabel
                                text: osdBlock.zoomDisplayText
                                color: leadingPanel.panelColor
                                font.pixelSize: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomRotateFontVideoPx", 32) * root._uniformScale
                                font.family: ScreenTools.fixedFontFamily
                                font.bold: false
                            }

                            Item {
                                width: Math.max(0, bottomBarBand.width - zoomValueLabel.width - rotateValueLabel.width - 2 * bottomBarRow.spacing)
                                height: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomBarHeightVideoPx", 22) * root._uniformScale

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    height: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomLineHeightVideoPx", 4) * root._uniformScale
                                    color: leadingPanel.panelColor
                                    opacity: 0.9
                                }

                                Canvas {
                                    width: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomMarkerWidthVideoPx", 18) * root._uniformScale
                                    height: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomMarkerHeightVideoPx", 14) * root._uniformScale
                                    x: {
                                        var span = osdBlock.lpZoomMax - osdBlock.lpZoomMin
                                        if (span <= 0) {
                                            return 0
                                        }
                                        var t = (osdBlock.zoomValueNorm - osdBlock.lpZoomMin) / span
                                        return t * (parent.width - width)
                                    }
                                    y: 0
                                    onPaint: {
                                        var ctx = getContext("2d")
                                        ctx.clearRect(0, 0, width, height)
                                        ctx.fillStyle = leadingPanel.panelColor
                                        ctx.beginPath()
                                        ctx.moveTo(0, height)
                                        ctx.lineTo(width, height)
                                        ctx.lineTo(width / 2, 0)
                                        ctx.closePath()
                                        ctx.fill()
                                    }
                                }
                            }

                            OverlayLabel {
                                id: rotateValueLabel
                                text: osdBlock.rotateText
                                color: leadingPanel.panelColor
                                font.pixelSize: root._panelLayoutNum(leadingPanel.pl, "bottomBar", "zoomRotateFontVideoPx", 32) * root._uniformScale
                                font.family: ScreenTools.fixedFontFamily
                                font.bold: false
                            }
                        }
                    }

                    Column {
                        id: leftModesColumn
                        z: -1
                        x: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "leftModes", "xRatio", 0)
                        y: headingBox.y
                        height: Math.max(0, bottomBarBand.y + bottomBarBand.height - headingBox.y)
                        spacing: 0
                        width: implicitWidth

                        Repeater {
                            model: root._leadingPanelModeLabels(osdBlock.cfg, "left")
                            delegate: Item {
                                implicitWidth: modeLeftLabel.implicitWidth
                                height: leftModesColumn.height > 0 ? (leftModesColumn.height / 3) : modeLeftLabel.implicitHeight

                                OverlayLabel {
                                    id: modeLeftLabel
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: leadingPanel.modeSelected(modelData, osdBlock.leftModeText) ? "white" : leadingPanel.panelColor
                                    font.pixelSize: leadingPanel.modeFont
                                    font.family: ScreenTools.fixedFontFamily
                                    font.bold: false

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: -root._panelLayoutNum(leadingPanel.pl, "leftModes", "paddingVideoPx", 6) * root._uniformScale
                                        color: leadingPanel.panelFill(leadingPanel.modeSelected(modelData, osdBlock.leftModeText))
                                        border.color: leadingPanel.panelColor
                                        border.width: leadingPanel.panelBorderWidth(leadingPanel.modeSelected(modelData, osdBlock.leftModeText))
                                        z: -1
                                    }
                                }
                            }
                        }
                    }

                    Item {
                        id: rightModesColumn
                        z: -1
                        anchors.right: parent.right
                        anchors.rightMargin: leadingPanel.width * root._panelLayoutNum(leadingPanel.pl, "rightModes", "rightMarginRatio", 0)
                        y: headingBox.y
                        height: Math.max(0, bottomBarBand.y + bottomBarBand.height - headingBox.y)
                        width: Math.max(
                            modeRightSingleLabel.implicitWidth + 2 * root._panelLayoutNum(leadingPanel.pl, "rightModes", "paddingVideoPx", 6) * root._uniformScale,
                            1)

                        readonly property real slotH: height > 0 ? (height / 3) : modeRightSingleLabel.implicitHeight

                        Item {
                            anchors.fill: parent

                            Item {
                                width: parent.width
                                height: rightModesColumn.slotH
                                y: osdBlock.rightModeSlotIndex * rightModesColumn.slotH

                                OverlayLabel {
                                    id: modeRightSingleLabel
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: osdBlock.rightModeText
                                    color: "white"
                                    font.pixelSize: leadingPanel.modeFont
                                    font.family: ScreenTools.fixedFontFamily
                                    font.bold: false
                                    horizontalAlignment: Text.AlignRight

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: -root._panelLayoutNum(leadingPanel.pl, "rightModes", "paddingVideoPx", 6) * root._uniformScale
                                        color: Qt.rgba(0, 1, 0, 0.35)
                                        border.color: leadingPanel.panelColor
                                        border.width: leadingPanel.selectionBorderW
                                        z: -1
                                    }
                                }
                            }
                        }
                    }
                }

                Row {
                    id: row
                    visible: !osdBlock.isSpeedTape && !osdBlock.isLeadingPanel
                    anchors.left: osdBlock.alignRight ? undefined : parent.left
                    anchors.right: osdBlock.alignRight ? parent.right : undefined
                    anchors.top: parent.top
                    spacing: ScreenTools.defaultFontPixelWidth * 0.5

                    Image {
                        visible: osdBlock.cfg && osdBlock.cfg.icon !== undefined && String(osdBlock.cfg.icon).length > 0
                        source: osdBlock.cfg && osdBlock.cfg.icon !== undefined ? osdBlock.cfg.icon : ""
                        width: visible ? ((osdBlock.cfg && osdBlock.cfg.iconSizeVideoPx !== undefined ? osdBlock.cfg.iconSizeVideoPx : 32) * root._uniformScale) : 0
                        height: visible ? width : 0
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        opacity: osdBlock.iconOpacity
                    }

                    Column {
                        spacing: 2 * root._uniformScale
                        Repeater {
                            model: osdBlock.lineList.length

                            delegate: OverlayLabel {
                                text: root._formatLine(osdBlock.lineList[index], osdBlock.labelText, osdBlock.valueText)
                                color: osdBlock.cfg && osdBlock.cfg.textColor !== undefined ? osdBlock.cfg.textColor : "#00FF00"
                                font.pixelSize: (osdBlock.cfg && osdBlock.cfg.fontSizeVideoPx !== undefined ? osdBlock.cfg.fontSizeVideoPx : 18) * root._uniformScale
                                font.family: ScreenTools.fixedFontFamily
                                font.bold: false
                                textFormat: Text.PlainText
                                width: osdBlock.alignRight ? osdBlock.blockWidth : implicitWidth
                                horizontalAlignment: osdBlock.alignRight ? Text.AlignRight : Text.AlignLeft
                            }
                        }
                    }
                }
            }
        }

        Item {
            id: centerCross
            visible: root._onlyDigitalEverReceived
                     && root._telemetryCacheValid
                     && root._centerCrossValid
                     && root._refW > 0
                     && root._refH > 0
            width: 28 * root._uniformScale
            height: 28 * root._uniformScale
            x: root._innerX + root._centerCrossX * root._uniformScale - width * 0.5
            y: root._innerY + root._centerCrossY * root._uniformScale - height * 0.5

            Rectangle {
                anchors.centerIn: parent
                width: parent.width
                height: Math.max(2, 2 * root._uniformScale)
                color: "#2EA7FF"
                radius: height / 2
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.max(2, 2 * root._uniformScale)
                height: parent.height
                color: "#2EA7FF"
                radius: width / 2
            }
        }

        Rectangle {
            id: primaryTargetRect
            visible: root._onlyDigitalEverReceived
                     && root._telemetryCacheValid
                     && root._primaryTargetValid
                     && root._hitStateValue === 2
                     && root._refW > 0
                     && root._refH > 0
            x: root._innerX + root._primaryTargetX * root._uniformScale
            y: root._innerY + root._primaryTargetY * root._uniformScale
            width: root._primaryTargetW * root._uniformScale
            height: root._primaryTargetH * root._uniformScale
            color: "transparent"
            border.color: "#FF0000"
            border.width: 2
        }

        Rectangle {
            id: secondaryTargetRect
            visible: root._onlyDigitalEverReceived
                     && root._secondaryTargetValid
                     && root._refW > 0
                     && root._refH > 0
            x: root._innerX + root._secondaryTargetX * root._uniformScale
            y: root._innerY + root._secondaryTargetY * root._uniformScale
            width: root._secondaryTargetW * root._uniformScale
            height: root._secondaryTargetH * root._uniformScale
            color: "transparent"
            border.color: "#00FF00"
            border.width: 2
        }

        Rectangle {
            id: tcrRect
            visible: root._onlyDigitalEverReceived
                     && root._tcrValid
                     && !root._aiMode
                     && root._refW > 0
                     && root._refH > 0
            z: 1
            x: root._innerX + root._tcrX * root._uniformScale
            y: root._innerY + root._tcrY * root._uniformScale
            width: root._tcrW * root._uniformScale
            height: root._tcrH * root._uniformScale
            color: "transparent"
            border.color: "#2EA7FF"
            border.width: 2
        }

        Rectangle {
            id: skelRangeRect
            visible: root._onlyDigitalEverReceived
                     && root._aiMode
                     && root._skelRangeValid
                     && root._refW > 0
                     && root._refH > 0
            z: 1
            x: root._innerX + root._skelRangeX * root._uniformScale
            y: root._innerY + root._skelRangeY * root._uniformScale
            width: root._skelRangeW * root._uniformScale
            height: root._skelRangeH * root._uniformScale
            color: "transparent"
            border.color: "#2EA7FF"
            border.width: 2
        }

        Repeater {
            model: root._aiMode ? root._aiRtRects.length : 0
            delegate: Rectangle {
                required property int index
                readonly property var _r: root._aiRtRects[index]
                z: 2
                x: root._innerX + _r.x * root._uniformScale
                y: root._innerY + _r.y * root._uniformScale
                width: _r.w * root._uniformScale
                height: _r.h * root._uniformScale
                color: "transparent"
                border.color: "#FF8C00"
                border.width: 2
            }
        }
    }
}
