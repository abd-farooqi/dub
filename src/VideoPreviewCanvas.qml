import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtMultimedia

Rectangle {
    id: root

    property url thumbUrl
    property url previewThumbUrl
    property bool previewCacheReady: false
    property bool compareOriginal: false
    property int videoWidth: 0
    property int videoHeight: 0
    property var masks: []
    property bool maskMode: false
    property string selectedMaskId: ""
    property var effectLayers: []
    property bool fxRegionMode: false
    property string selectedFxLayerId: ""
    property bool playing: false
    property bool hasVideoFrame: false
    property real currentSeconds: 0
    property real trimStart: 0
    property real trimEnd: 0
    property real playbackSpeed: 1.0
    property real effectiveDuration: 0
    property bool interactive: true
    property color accentColor: "#FFD60A"

    // Live edit preview properties
    property bool flipHorizontal: false
    property int rotateDegrees: 0
    property string aspectRatio: "original"
    property string reframeMode: "crop"
    property real reframeOffset: 0.0
    property string colorPreset: "none"
    property real colorBrightness: 0.0
    property real colorContrast: 0.0
    property real colorSaturation: 0.0
    property real colorWarmth: 0.0
    property real colorGamma: 0.0
    property real sharpenAmount: 0.0
    property bool vignette: false
    property string videoEffect: "none"
    property real filmGrain: 0.0
    property real chromaShift: 0.0
    property real bloomAmount: 0.0
    property real blurAmount: 0.0
    property bool cinemaBars: false
    property string frameStyle: "none"
    property real zoomLevel: 1.0
    property bool videoFadeIn: false
    property bool videoFadeOut: false
    property string overlayText: ""
    property string overlayPosition: "bottom"
    property string overlayStyle: "pill"
    property string overlaySize: "medium"
    property string overlayTiming: "full"
    property bool safeZonesVisible: false

    // Live Photo Montage & Hook + Beat-Drop properties
    property var clips: []
    property bool hasPhotos: false
    property bool hookEnabled: false
    property real beatDropSec: 2.5
    property string clipTransition: "cut"
    property real transitionDuration: 0.30
    property string photoMotion: "none"
    property url hookImageUrl
    property real hookImageScale: 0.28
    property real hookImageY: 0.66
    property url emblemUrl
    property real emblemOpacity: 0.78
    property real emblemScale: 0.34
    property string emblemTiming: "drop"

    property alias videoOutput: liveVideoOutput

    signal togglePlayback()
    signal maskCreated(int x, int y, int w, int h)
    signal maskSelected(string maskId)
    signal maskRemoveRequested(string maskId)
    signal fxRegionCreated(int x, int y, int w, int h)
    signal fxLayerSelected(string layerId)
    signal fxLayerRemoveRequested(string layerId)
    signal reframeOffsetDragged(real offset)

    readonly property bool gpuEffectsAvailable: root.GraphicsInfo.api !== GraphicsInfo.Software && root.GraphicsInfo.api !== GraphicsInfo.Unknown
    readonly property bool drawingMode: root.maskMode || root.fxRegionMode
    readonly property bool showingRenderedPreview: root.previewCacheReady && !root.compareOriginal && !root.drawingMode
    readonly property bool liveEditsActive: !root.drawingMode && !root.compareOriginal && !root.showingRenderedPreview
    readonly property real liveBlurLevel: Math.min(1.0, root.blurAmount + (root.sharpenAmount < -0.01 ? Math.abs(root.sharpenAmount) * 0.45 : 0.0))
    readonly property bool hasColorEffect: (root.colorPreset !== "none" && root.colorPreset !== "") ||
                                           Math.abs(root.colorBrightness) > 0.005 ||
                                           Math.abs(root.colorContrast) > 0.005 ||
                                           Math.abs(root.colorSaturation) > 0.005 ||
                                           Math.abs(root.colorWarmth) > 0.005 ||
                                           Math.abs(root.colorGamma) > 0.005 ||
                                           root.liveBlurLevel > 0.01 ||
                                           root.videoEffect === "vhs" ||
                                           root.videoEffect === "glitch" ||
                                           root.videoEffect === "dreamy"
    readonly property bool canDragReframe: root.liveEditsActive && root.aspectRatio !== "original" && root.reframeMode === "crop"

    radius: Math.min(6, theme.radius)
    color: "#0b0b0d"
    border.width: root.drawingMode ? 2 : 1
    border.color: root.fxRegionMode ? "#38bdf8" : (root.maskMode ? root.accentColor : "#23232c")
    clip: true

    function isQuarterTurn() {
        var r = ((root.rotateDegrees % 360) + 360) % 360
        return r === 90 || r === 270
    }

    readonly property bool livePhotoMontage: root.hasPhotos && root.clips && root.clips.length > 0 && !root.showingRenderedPreview
    readonly property var activeClipState: {
        var def = { index: 0, url: root.thumbUrl, isImage: false, localT: 0.0, dur: 1.0, prog: 0.0, isHookShot: false }
        if (!root.livePhotoMontage)
            return def
        var list = root.clips
        var t = Math.max(0.0, root.currentSeconds)
        var picked = 0
        for (var i = 0; i < list.length; i++) {
            var s = Number(list[i].visualStartSec)
            if (isNaN(s)) s = Number(list[i].startSec)
            if (isNaN(s)) s = 0
            if (t >= s - 0.001)
                picked = i
            else
                break
        }
        var c = list[picked]
        var cStart = Number(c.visualStartSec)
        if (isNaN(cStart)) cStart = Number(c.startSec) || 0.0
        var cEnd = Number(c.endSec)
        var cDur = (!isNaN(cEnd) && cEnd > cStart)
            ? Math.max(0.08, cEnd - cStart)
            : Math.max(0.15, Number(c.duration) || 1.0)
        var loc = Math.max(0.0, t - cStart)
        var p = Math.max(0.0, Math.min(1.0, loc / cDur))
        return {
            index: picked,
            url: (c.isImage && c.thumbUrl && c.thumbUrl.toString() !== "") ? c.thumbUrl : root.thumbUrl,
            isImage: !!c.isImage,
            localT: loc,
            dur: cDur,
            prog: p,
            isHookShot: root.hookEnabled && picked === 0
        }
    }
    readonly property real livePhotoZoom: {
        if (!root.liveEditsActive || !root.livePhotoMontage || !root.activeClipState.isImage)
            return 1.0
        if (root.photoMotion === "none" || root.photoMotion === "")
            return 1.0
        var st = root.activeClipState
        var ease = st.prog * st.prog * (3.0 - 2.0 * st.prog)
        if (st.isHookShot)
            return 1.0 + 0.09 * ease
        if (root.photoMotion === "zoom_punch") {
            var punchDur = Math.max(0.14, st.dur * 0.36)
            var rem = Math.max(0.0, 1.0 - st.localT / punchDur)
            return 1.04 + 0.16 * rem * rem
        }
        if (root.photoMotion === "ken_burns")
            return (st.index % 2 === 0) ? (1.0 + 0.14 * ease) : (1.14 - 0.14 * ease)
        if (root.photoMotion === "alternating_pan")
            return 1.12
        return 1.0
    }
    readonly property real livePhotoPanX: {
        if (!root.liveEditsActive || !root.livePhotoMontage || !root.activeClipState.isImage)
            return 0.0
        if (root.photoMotion !== "alternating_pan" || root.activeClipState.isHookShot)
            return 0.0
        var st = root.activeClipState
        var ease = st.prog * st.prog * (3.0 - 2.0 * st.prog)
        var dir = (st.index % 2 === 0) ? (ease - 0.5) : (0.5 - ease)
        return dir * 0.08
    }
    readonly property real liveCutFlashAlpha: {
        if (!root.liveEditsActive || !root.livePhotoMontage || !root.playing)
            return 0.0
        if (root.clipTransition !== "flash" || root.activeClipState.index <= 0)
            return 0.0
        var winLen = Math.max(0.08, Math.min(0.20, root.transitionDuration))
        if (root.activeClipState.localT >= winLen)
            return 0.0
        return Math.pow(1.0 - root.activeClipState.localT / winLen, 2) * 0.72
    }
    readonly property real liveCutBlackAlpha: {
        if (!root.liveEditsActive || !root.livePhotoMontage || !root.playing)
            return 0.0
        if (root.clipTransition !== "fadeblack" || root.activeClipState.index <= 0)
            return 0.0
        var winLen = Math.max(0.10, Math.min(0.24, root.transitionDuration))
        if (root.activeClipState.localT >= winLen)
            return 0.0
        return (1.0 - root.activeClipState.localT / winLen) * 0.78
    }
    readonly property bool textVisibleAtPlayhead: {
        if (root.overlayText.trim() === "")
            return false
        if (!root.hookEnabled || root.overlayTiming === "full")
            return true
        if (root.overlayTiming === "hook")
            return root.currentSeconds < root.beatDropSec - 0.005
        if (root.overlayTiming === "drop")
            return root.currentSeconds >= root.beatDropSec - 0.005
        return true
    }
    readonly property bool hookImageVisibleAtPlayhead: {
        if (root.hookImageUrl.toString() === "")
            return false
        if (!root.hookEnabled)
            return true
        return root.currentSeconds < root.beatDropSec - 0.005
    }
    readonly property bool emblemVisibleAtPlayhead: {
        if (root.emblemUrl.toString() === "")
            return false
        if (!root.hookEnabled || root.emblemTiming === "full")
            return true
        if (root.emblemTiming === "drop")
            return root.currentSeconds >= root.beatDropSec - 0.005
        if (root.emblemTiming === "hook")
            return root.currentSeconds < root.beatDropSec - 0.005
        return true
    }

    function targetAspectValue() {
        if (root.aspectRatio === "9:16") return 9.0 / 16.0
        if (root.aspectRatio === "3:4") return 3.0 / 4.0
        if (root.aspectRatio === "4:5") return 4.0 / 5.0
        if (root.aspectRatio === "1:1") return 1.0
        if (root.aspectRatio === "16:9") return 16.0 / 9.0
        return 0.0
    }

    // Raw uncropped, unrotated stage metrics inside contentArea (for 1:1 mask drawing & original compare).
    function rawMetrics() {
        var cw = Math.max(1, contentArea.width)
        var ch = Math.max(1, contentArea.height)
        var vw = root.videoWidth > 0 ? root.videoWidth : cw
        var vh = root.videoHeight > 0 ? root.videoHeight : ch
        var scale = Math.min(cw / vw, ch / vh)
        var stageW = vw * scale
        var stageH = vh * scale
        return {
            x: (cw - stageW) * 0.5,
            y: (ch - stageH) * 0.5,
            w: stageW,
            h: stageH,
            scale: scale
        }
    }

    // Live edited viewport metrics (after flip/rotate and aspect ratio reframe).
    function viewportMetrics() {
        var cw = Math.max(1, contentArea.width)
        var ch = Math.max(1, contentArea.height)
        var vw = root.videoWidth > 0 ? root.videoWidth : cw
        var vh = root.videoHeight > 0 ? root.videoHeight : ch
        var qt = isQuarterTurn()
        var effW = qt ? vh : vw
        var effH = qt ? vw : vh
        var srcAR = effW / Math.max(1, effH)
        var targetAR = targetAspectValue()
        var vpAR = targetAR > 0 ? targetAR : srcAR

        var vpW, vpH
        if (cw / ch > vpAR) {
            vpH = ch
            vpW = vpH * vpAR
        } else {
            vpW = cw
            vpH = vpW / vpAR
        }

        // Cover scale for Crop & Fill mode and Blur Background layer
        var coverScale = Math.max(vpW / effW, vpH / effH)
        var coverW = effW * coverScale
        var coverH = effH * coverScale
        var off = Math.max(-1.0, Math.min(1.0, root.reframeOffset))
        var coverX = -(coverW - vpW) * (off + 1.0) * 0.5
        var coverY = -(coverH - vpH) * (off + 1.0) * 0.5

        // Contain scale for Blur Background crisp foreground
        var containScale = Math.min(vpW / effW, vpH / effH)
        var containW = effW * containScale
        var containH = effH * containScale

        var isBlur = root.aspectRatio !== "original" && root.reframeMode === "blur"
        var fgW = isBlur ? containW : coverW
        var fgH = isBlur ? containH : coverH

        return {
            x: (cw - vpW) * 0.5,
            y: (ch - vpH) * 0.5,
            w: vpW,
            h: vpH,
            effW: effW,
            effH: effH,
            coverW: coverW,
            coverH: coverH,
            coverX: coverX,
            coverY: coverY,
            overflowX: Math.max(0, coverW - vpW),
            overflowY: Math.max(0, coverH - vpH),
            fgW: fgW,
            fgH: fgH,
            fgX: isBlur ? (vpW - fgW) * 0.5 : coverX,
            fgY: isBlur ? (vpH - fgH) * 0.5 : coverY,
            fgInnerW: qt ? fgH : fgW,
            fgInnerH: qt ? fgW : fgH,
            bgInnerW: qt ? coverH : coverW,
            bgInnerH: qt ? coverW : coverH
        }
    }

    // Live opacity for Video Fade In / Fade Out during playback.
    readonly property real liveFadeOpacity: {
        if (!root.liveEditsActive || !root.playing)
            return 1.0
        if (!root.videoFadeIn && !root.videoFadeOut)
            return 1.0
        var clipStart = Math.max(0, root.trimStart)
        var clipEnd = root.trimEnd > clipStart ? root.trimEnd : (clipStart + Math.max(0.5, root.effectiveDuration))
        var clipDur = Math.max(0.2, clipEnd - clipStart)
        var rel = Math.max(0, root.currentSeconds - clipStart)
        var spd = Math.max(0.25, root.playbackSpeed)
        var effDur = Math.max(0.2, root.effectiveDuration > 0 ? root.effectiveDuration : (clipDur / spd))
        var alpha = 1.0
        if (root.videoFadeIn && effDur > 0.5) {
            var fadeInSrc = Math.min(0.4, effDur * 0.25) * spd
            if (fadeInSrc > 0.01 && rel < fadeInSrc)
                alpha = Math.min(alpha, Math.max(0.0, rel / fadeInSrc))
        }
        if (root.videoFadeOut && effDur > 0.8) {
            var fadeOutSrc = Math.min(0.5, effDur * 0.15) * spd
            var rem = clipDur - rel
            if (fadeOutSrc > 0.01 && rem < fadeOutSrc)
                alpha = Math.min(alpha, Math.max(0.0, rem / fadeOutSrc))
        }
        return alpha
    }

    // Composes all 12 color presets with fine-tuning sliders to match FFmpeg color filters.
    readonly property var colorParams: {
        var base = { brightness: 0.0, contrast: 0.0, saturation: 0.0, colorization: 0.0, tint: "#ffffff" }
        switch (root.colorPreset) {
        case "phonk":
            base = { brightness: -0.04, contrast: 0.28, saturation: -0.08, colorization: 0.07, tint: "#6b84a6" }
            break
        case "warm":
            base = { brightness: 0.03, contrast: 0.05, saturation: 0.14, colorization: 0.14, tint: "#ffb86c" }
            break
        case "moody":
            base = { brightness: -0.07, contrast: 0.16, saturation: -0.24, colorization: 0.16, tint: "#4a78a8" }
            break
        case "vivid":
            base = { brightness: 0.04, contrast: 0.12, saturation: 0.36, colorization: 0.0, tint: "#ffffff" }
            break
        case "crisp":
            base = { brightness: 0.02, contrast: 0.16, saturation: 0.08, colorization: 0.0, tint: "#ffffff" }
            break
        case "bw":
            base = { brightness: 0.0, contrast: 0.18, saturation: -1.0, colorization: 0.0, tint: "#ffffff" }
            break
        case "teal_orange":
            base = { brightness: 0.0, contrast: 0.14, saturation: 0.18, colorization: 0.14, tint: "#e09f5a" }
            break
        case "vintage":
            base = { brightness: 0.03, contrast: -0.08, saturation: -0.26, colorization: 0.18, tint: "#d9b382" }
            break
        case "cyberpunk":
            base = { brightness: 0.02, contrast: 0.24, saturation: 0.40, colorization: 0.22, tint: "#c048ff" }
            break
        case "noir":
            base = { brightness: -0.08, contrast: 0.34, saturation: -1.0, colorization: 0.0, tint: "#ffffff" }
            break
        case "sepia":
            base = { brightness: 0.02, contrast: 0.06, saturation: -0.65, colorization: 0.38, tint: "#c69458" }
            break
        case "pastel":
            base = { brightness: 0.08, contrast: -0.14, saturation: -0.20, colorization: 0.10, tint: "#f5d0fe" }
            break
        case "golden":
            base = { brightness: 0.04, contrast: 0.08, saturation: 0.22, colorization: 0.22, tint: "#f59e0b" }
            break
        }
        var b = Math.max(-0.9, Math.min(0.9, base.brightness + root.colorBrightness + root.colorGamma * 0.45))
        var c = Math.max(-0.9, Math.min(0.9, base.contrast + root.colorContrast))
        var isMono = (root.colorPreset === "bw" || root.colorPreset === "noir")
        var s = isMono ? -1.0 : Math.max(-1.0, Math.min(1.0, base.saturation + root.colorSaturation))
        if (root.videoEffect === "vhs") {
            s = Math.max(-1.0, s - 0.14)
            c = Math.min(0.9, c + 0.08)
        } else if (root.videoEffect === "glitch") {
            c = Math.min(0.9, c + 0.16)
            s = Math.min(1.0, s + 0.18)
        } else if (root.videoEffect === "dreamy") {
            b = Math.min(0.9, b + 0.08)
            c = Math.max(-0.9, c - 0.06)
        }
        var col = base.colorization
        var tint = base.tint
        if (Math.abs(root.colorWarmth) > 0.005) {
            var warmAmt = Math.min(0.32, Math.abs(root.colorWarmth) * 0.28)
            if (col < 0.01) {
                col = warmAmt
                tint = root.colorWarmth > 0 ? "#ffb86c" : "#5ca4ff"
            } else {
                var sameWarm = (root.colorPreset === "warm" && root.colorWarmth > 0) ||
                               (root.colorPreset === "golden" && root.colorWarmth > 0) ||
                               (root.colorPreset === "moody" && root.colorWarmth < 0)
                if (sameWarm) {
                    col = Math.min(0.38, col + warmAmt)
                } else {
                    var diff = warmAmt - col
                    if (diff > 0) {
                        col = diff
                        tint = root.colorWarmth > 0 ? "#ffb86c" : "#5ca4ff"
                    } else {
                        col = Math.max(0.0, col - warmAmt)
                    }
                }
            }
        }
        return { brightness: b, contrast: c, saturation: s, colorization: col, tint: tint }
    }

    Item {
        id: contentArea
        anchors.fill: parent
        anchors.margins: 4

        readonly property var rm: {
            var _w = width
            var _h = height
            var _vw = root.videoWidth
            var _vh = root.videoHeight
            return root.rawMetrics()
        }

        readonly property var vm: {
            var _w = width
            var _h = height
            var _vw = root.videoWidth
            var _vh = root.videoHeight
            var _rot = root.rotateDegrees
            var _ar = root.aspectRatio
            var _rm = root.reframeMode
            var _ro = root.reframeOffset
            return root.viewportMetrics()
        }

        // Source stage: displays raw video directly in mask/compare/rendered-preview modes,
        // and streams its live texture into frameViewport when liveEditsActive is true.
        Item {
            id: rawMediaStage
            x: root.showingRenderedPreview ? 0 : contentArea.rm.x
            y: root.showingRenderedPreview ? 0 : contentArea.rm.y
            width: root.showingRenderedPreview ? contentArea.width : contentArea.rm.w
            height: root.showingRenderedPreview ? contentArea.height : contentArea.rm.h

            Item {
                id: rawMediaItem
                anchors.fill: parent

                Image {
                    id: posterImage
                    anchors.fill: parent
                    source: root.showingRenderedPreview && root.previewThumbUrl.toString() !== ""
                        ? root.previewThumbUrl
                        : (root.livePhotoMontage ? root.activeClipState.url : root.thumbUrl)
                    fillMode: root.showingRenderedPreview
                        ? Image.PreserveAspectFit
                        : (root.livePhotoMontage ? Image.PreserveAspectCrop : Image.Stretch)
                    smooth: true
                    cache: root.livePhotoMontage
                    visible: {
                        // When holding Compare or editing masks/regions while a rendered preview is loaded, force original poster.
                        if ((root.compareOriginal || root.drawingMode) && root.previewCacheReady)
                            return true
                        if (root.livePhotoMontage)
                            return true
                        return !root.playing || !root.hasVideoFrame
                    }
                }

                VideoOutput {
                    id: liveVideoOutput
                    anchors.fill: parent
                    fillMode: VideoOutput.PreserveAspectFit
                    visible: {
                        if ((root.compareOriginal || root.drawingMode) && root.previewCacheReady)
                            return false
                        if (root.livePhotoMontage)
                            return false
                        return root.playing || root.hasVideoFrame
                    }
                }
            }
        }

        // Live Edit Viewport: Crop & Fill / Blur Background -> Color Preset -> Vignette -> Text Overlay
        Rectangle {
            id: frameViewport
            visible: root.liveEditsActive
            x: contentArea.vm.x
            y: contentArea.vm.y
            width: contentArea.vm.w
            height: contentArea.vm.h
            color: "#000000"
            clip: true
            z: 1

            // Composed video layers with native in-place MultiEffect color grading via layer.effect
            // (guarded by gpuEffectsAvailable so Qt's software backend never blanks the video frame).
            Item {
                id: composedMedia
                anchors.fill: parent
                opacity: root.liveFadeOpacity
                layer.enabled: root.gpuEffectsAvailable && root.liveEditsActive && root.hasColorEffect
                layer.smooth: true
                layer.effect: MultiEffect {
                    brightness: root.colorParams.brightness
                    contrast: root.colorParams.contrast
                    saturation: root.colorParams.saturation
                    colorization: root.colorParams.colorization
                    colorizationColor: root.colorParams.tint
                    blurEnabled: root.liveBlurLevel > 0.01
                    blur: root.liveBlurLevel
                    blurMax: 36
                    autoPaddingEnabled: false
                }

                // Blurred scaled background layer (only in Blur Background reframe mode)
                Item {
                    id: blurBgLayer
                    visible: root.aspectRatio !== "original" && root.reframeMode === "blur"
                    anchors.centerIn: parent
                    width: contentArea.vm.coverW
                    height: contentArea.vm.coverH
                    layer.enabled: root.gpuEffectsAvailable && visible && root.liveEditsActive
                    layer.smooth: true
                    layer.effect: MultiEffect {
                        blurEnabled: true
                        blur: 0.85
                        blurMax: 48
                        autoPaddingEnabled: false
                    }

                    Item {
                        width: contentArea.vm.bgInnerW
                        height: contentArea.vm.bgInnerH
                        anchors.centerIn: parent
                        transform: [
                            Scale {
                                origin.x: width * 0.5
                                origin.y: height * 0.5
                                xScale: (root.flipHorizontal ? -1 : 1) * root.zoomLevel * root.livePhotoZoom
                                yScale: root.zoomLevel * root.livePhotoZoom
                            },
                            Translate {
                                x: root.livePhotoPanX * width
                            },
                            Rotation {
                                origin.x: width * 0.5
                                origin.y: height * 0.5
                                angle: root.rotateDegrees
                            }
                        ]

                        Image {
                            anchors.fill: parent
                            visible: root.livePhotoMontage
                            source: root.livePhotoMontage ? root.activeClipState.url : ""
                            fillMode: Image.PreserveAspectCrop
                            smooth: true
                            cache: true
                        }

                        ShaderEffectSource {
                            anchors.fill: parent
                            visible: !root.livePhotoMontage
                            sourceItem: rawMediaItem
                            live: root.liveEditsActive && blurBgLayer.visible && !root.livePhotoMontage
                            smooth: true
                        }
                    }
                }

                // Subtle darkening behind crisp foreground in Blur Background mode
                Rectangle {
                    visible: blurBgLayer.visible
                    anchors.fill: parent
                    color: "#22000000"
                }

                // Crisp foreground layer (contained in Blur mode, covered + focal-offset in Crop / Original)
                Item {
                    id: fgLayer
                    x: contentArea.vm.fgX
                    y: contentArea.vm.fgY
                    width: contentArea.vm.fgW
                    height: contentArea.vm.fgH

                    Item {
                        width: contentArea.vm.fgInnerW
                        height: contentArea.vm.fgInnerH
                        anchors.centerIn: parent
                        transform: [
                            Scale {
                                origin.x: width * 0.5
                                origin.y: height * 0.5
                                xScale: (root.flipHorizontal ? -1 : 1) * root.zoomLevel * root.livePhotoZoom
                                yScale: root.zoomLevel * root.livePhotoZoom
                            },
                            Translate {
                                x: root.livePhotoPanX * width
                            },
                            Rotation {
                                origin.x: width * 0.5
                                origin.y: height * 0.5
                                angle: root.rotateDegrees
                            }
                        ]

                        Image {
                            anchors.fill: parent
                            visible: root.livePhotoMontage
                            source: root.livePhotoMontage ? root.activeClipState.url : ""
                            fillMode: Image.PreserveAspectCrop
                            smooth: true
                            cache: true
                        }

                        ShaderEffectSource {
                            anchors.fill: parent
                            visible: !root.livePhotoMontage
                            sourceItem: rawMediaItem
                            hideSource: root.liveEditsActive && !root.livePhotoMontage
                            live: root.liveEditsActive && !root.livePhotoMontage
                            smooth: true
                        }
                    }
                }
            }

            // Live Vignette radial darkening overlay
            Canvas {
                id: vignetteCanvas
                anchors.fill: parent
                visible: root.liveEditsActive && root.vignette
                opacity: root.liveFadeOpacity
                z: 2
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    var cx = width * 0.5
                    var cy = height * 0.5
                    var maxR = Math.sqrt(cx * cx + cy * cy)
                    if (maxR <= 1) return
                    var grad = ctx.createRadialGradient(cx, cy, maxR * 0.35, cx, cy, maxR)
                    grad.addColorStop(0.0, "rgba(0, 0, 0, 0.0)")
                    grad.addColorStop(0.62, "rgba(0, 0, 0, 0.16)")
                    grad.addColorStop(1.0, "rgba(0, 0, 0, 0.68)")
                    ctx.fillStyle = grad
                    ctx.fillRect(0, 0, width, height)
                }
            }

            // Live Creative Overlays (VHS scanlines, Film Grain, Soft Bloom haze)
            Canvas {
                id: fxOverlayCanvas
                anchors.fill: parent
                visible: root.liveEditsActive && (root.videoEffect === "vhs" || root.videoEffect === "dreamy" ||
                         root.filmGrain > 0.01 || root.bloomAmount > 0.01)
                opacity: root.liveFadeOpacity
                z: 2
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                Connections {
                    target: root
                    function onVideoEffectChanged() { if (fxOverlayCanvas.visible) fxOverlayCanvas.requestPaint() }
                    function onFilmGrainChanged() { if (fxOverlayCanvas.visible) fxOverlayCanvas.requestPaint() }
                    function onBloomAmountChanged() { if (fxOverlayCanvas.visible) fxOverlayCanvas.requestPaint() }
                }
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    if (width < 4 || height < 4) return

                    // Soft dreamy bloom haze
                    var bloom = Math.max(root.bloomAmount, root.videoEffect === "dreamy" ? 0.45 : 0.0)
                    if (bloom > 0.01) {
                        var grad = ctx.createRadialGradient(width * 0.5, height * 0.45, 0, width * 0.5, height * 0.5, Math.max(width, height) * 0.65)
                        grad.addColorStop(0.0, "rgba(255, 248, 232, " + (bloom * 0.24).toFixed(3) + ")")
                        grad.addColorStop(1.0, "rgba(255, 240, 220, 0.0)")
                        ctx.fillStyle = grad
                        ctx.fillRect(0, 0, width, height)
                    }

                    // VHS subtle CRT scanlines
                    if (root.videoEffect === "vhs") {
                        ctx.fillStyle = "rgba(0, 0, 0, 0.18)"
                        for (var y = 0; y < height; y += 3)
                            ctx.fillRect(0, y, width, 1)
                    }

                    // Organic deterministic film grain texture
                    var grain = Math.max(root.filmGrain, root.videoEffect === "vhs" ? 0.35 : 0.0)
                    if (grain > 0.01) {
                        var count = Math.min(2200, Math.round(grain * 1800))
                        var seed = 1337
                        for (var i = 0; i < count; i++) {
                            seed = (seed * 1664525 + 1013904223) % 4294967296
                            var gx = (seed / 4294967296.0) * width
                            seed = (seed * 1664525 + 1013904223) % 4294967296
                            var gy = (seed / 4294967296.0) * height
                            ctx.fillStyle = (i % 2 === 0)
                                ? ("rgba(255,255,255," + (grain * 0.18).toFixed(3) + ")")
                                : ("rgba(0,0,0," + (grain * 0.22).toFixed(3) + ")")
                            ctx.fillRect(gx, gy, 1.5, 1.5)
                        }
                    }
                }
            }

            // Live Cinema 2.35:1 Letterbox Bars
            Rectangle {
                visible: root.liveEditsActive && root.cinemaBars
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: Math.round(parent.height * 0.12)
                color: "#000000"
                z: 2
            }
            Rectangle {
                visible: root.liveEditsActive && root.cinemaBars
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: Math.round(parent.height * 0.12)
                color: "#000000"
                z: 2
            }

            // Live Decorative Frame Styles (Thin White, Polaroid, Film Strip)
            Rectangle {
                visible: root.liveEditsActive && root.frameStyle === "thin"
                anchors.fill: parent
                color: "transparent"
                border.color: "#ebffffff"
                border.width: Math.max(3, Math.round(Math.min(parent.width, parent.height) / 48))
                z: 2
            }
            Item {
                visible: root.liveEditsActive && root.frameStyle === "polaroid"
                anchors.fill: parent
                z: 2
                Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: Math.max(6, parent.height * 0.04); color: "#f6f5f0" }
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: Math.max(18, parent.height * 0.13); color: "#f6f5f0" }
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left; width: Math.max(6, parent.width * 0.04); color: "#f6f5f0" }
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right; width: Math.max(6, parent.width * 0.04); color: "#f6f5f0" }
            }
            Item {
                visible: root.liveEditsActive && root.frameStyle === "film"
                anchors.fill: parent
                z: 2
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left; width: Math.max(8, parent.width * 0.045); color: "#08080a" }
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right; width: Math.max(8, parent.width * 0.045); color: "#08080a" }
            }

            // Live Cut Transition Flash / Dip-Black pulse during instant photo-montage playback
            Rectangle {
                visible: root.liveCutFlashAlpha > 0.01
                anchors.fill: parent
                color: "#ffffff"
                opacity: root.liveCutFlashAlpha
                z: 2
            }
            Rectangle {
                visible: root.liveCutBlackAlpha > 0.01
                anchors.fill: parent
                color: "#000000"
                opacity: root.liveCutBlackAlpha
                z: 2
            }

            // Live Quick Text Overlay (5 typography styles & 3 sizes) with Hook / Drop / Full timing
            Rectangle {
                id: textOverlayBox
                visible: root.liveEditsActive && root.textVisibleAtPlayhead
                z: 3
                anchors.horizontalCenter: parent.horizontalCenter
                y: {
                    if (root.overlayPosition === "top")
                        return Math.max(root.aspectRatio !== "original" ? 30 : 10, frameViewport.height * 0.09)
                    if (root.overlayPosition === "center")
                        return (frameViewport.height - height) * 0.5
                    return Math.max(10, frameViewport.height - height - frameViewport.height * 0.08)
                }
                radius: Math.min(4, theme.radius)
                color: root.overlayStyle === "pill" ? "#73000000" : "transparent"
                implicitWidth: Math.min(frameViewport.width - 16, previewTextLbl.implicitWidth + (root.overlayStyle === "pill" ? 18 : 6))
                implicitHeight: previewTextLbl.implicitHeight + (root.overlayStyle === "pill" ? 10 : 4)

                Label {
                    id: previewTextLbl
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, Math.max(20, frameViewport.width - 32))
                    horizontalAlignment: Text.AlignHCenter
                    text: root.overlayText.trim()
                    font.pixelSize: {
                        var div = root.overlaySize === "small" ? 23 : (root.overlaySize === "large" ? 13 : 17)
                        return Math.max(11, Math.min(34, Math.round(frameViewport.height / div)))
                    }
                    font.weight: root.overlayStyle === "minimal" ? Font.Medium : Font.Black
                    color: root.overlayStyle === "neon" ? root.accentColor
                         : root.overlayStyle === "cinema" ? "#fde047"
                         : "#ffffff"
                    style: root.overlayStyle === "minimal" ? Text.Raised : Text.Outline
                    styleColor: root.overlayStyle === "minimal" ? "#aa000000" : "#ff000000"
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
            }

            // Live Hook Sticker / Flag PNG Overlay (visible during Hook buildup)
            Image {
                id: hookPngOverlay
                visible: root.liveEditsActive && root.hookImageVisibleAtPlayhead
                source: root.hookImageUrl
                fillMode: Image.PreserveAspectFit
                smooth: true
                cache: true
                width: Math.max(20, frameViewport.width * Math.max(0.10, Math.min(0.65, root.hookImageScale)))
                height: sourceSize.width > 0 ? (width * sourceSize.height / sourceSize.width) : (width * 0.6)
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round(frameViewport.height * Math.max(0.10, Math.min(0.90, root.hookImageY)) - height * 0.5)
                opacity: root.liveFadeOpacity
                z: 3
            }

            // Live Center Drop Emblem / Watermark PNG Overlay (visible during Drop or Full)
            Image {
                id: emblemPngOverlay
                visible: root.liveEditsActive && root.emblemVisibleAtPlayhead
                source: root.emblemUrl
                fillMode: Image.PreserveAspectFit
                smooth: true
                cache: true
                width: Math.max(24, frameViewport.width * Math.max(0.10, Math.min(0.75, root.emblemScale)))
                height: sourceSize.width > 0 ? (width * sourceSize.height / sourceSize.width) : width
                anchors.centerIn: parent
                opacity: Math.max(0.10, Math.min(1.0, root.emblemOpacity)) * root.liveFadeOpacity
                z: 3
            }

            // Safe-Zone Guides overlay for 9:16 Reels / TikTok / Shorts (and proportional portrait/landscape guides)
            Canvas {
                id: safeZoneCanvas
                anchors.fill: parent
                visible: root.liveEditsActive && root.safeZonesVisible
                z: 4
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    if (width < 20 || height < 20) return

                    var portrait = height >= width
                    var topH = portrait ? height * 0.12 : height * 0.08
                    var botH = portrait ? height * 0.22 : height * 0.12
                    var rightW = portrait ? width * 0.17 : width * 0.06
                    var leftW = portrait ? width * 0.04 : width * 0.06

                    // Translucent dead-zone shading
                    ctx.fillStyle = "rgba(239, 68, 68, 0.22)"
                    // Top header UI bar
                    ctx.fillRect(0, 0, width, topH)
                    // Bottom caption & audio ticker bar
                    ctx.fillRect(0, height - botH, width, botH)
                    // Right action column (Like / Comment / Share icons on Reels / TikTok / Shorts)
                    if (portrait) {
                        var actTop = height * 0.42
                        var actBot = height - botH
                        ctx.fillRect(width - rightW, actTop, rightW, Math.max(0, actBot - actTop))
                    }

                    // Crisp dashed inner safe-area frame
                    ctx.save()
                    ctx.strokeStyle = "rgba(255, 255, 255, 0.72)"
                    ctx.lineWidth = 1
                    ctx.setLineDash([4, 4])
                    var safeX = leftW
                    var safeY = topH
                    var safeW = Math.max(10, width - leftW - rightW)
                    var safeH = Math.max(10, height - topH - botH)
                    ctx.strokeRect(safeX + 0.5, safeY + 0.5, safeW - 1, safeH - 1)
                    ctx.restore()

                    // Subtle zone labels
                    ctx.fillStyle = "rgba(255, 255, 255, 0.80)"
                    ctx.font = "600 9px sans-serif"
                    if (topH >= 16) {
                        if (root.aspectRatio !== "original") {
                            ctx.textAlign = "left"
                            ctx.fillText(qsTr("TOP UI"), leftW + 4, topH * 0.62)
                        } else {
                            ctx.textAlign = "center"
                            ctx.fillText(qsTr("TOP UI"), width * 0.5, topH * 0.62)
                        }
                    }
                    if (botH >= 20) {
                        ctx.textAlign = "center"
                        ctx.fillText(qsTr("CAPTIONS / AUDIO"), width * 0.5, height - botH * 0.42)
                    }
                }
                Connections {
                    target: translator
                    function onChanged() { safeZoneCanvas.requestPaint() }
                }
            }

            // Subtle viewport frame border & aspect badge when reframed
            Rectangle {
                visible: root.aspectRatio !== "original"
                anchors.fill: parent
                color: "transparent"
                border.color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.55)
                border.width: 1
                z: 4

                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 5
                    radius: Math.min(4, theme.radius)
                    color: "#cc111116"
                    border.color: Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.6)
                    border.width: 1
                    implicitWidth: arLbl.implicitWidth + 10
                    implicitHeight: 20

                    Label {
                        id: arLbl
                        anchors.centerIn: parent
                        text: root.reframeMode === "blur"
                            ? qsTr("%1 · Blur").arg(root.aspectRatio)
                            : root.aspectRatio
                        font.pixelSize: 10
                        font.family: "monospace"
                        color: root.accentColor
                    }
                }
            }
        }

        // Mask overlay container (shown in maskMode at exact 1:1 uncropped/untransformed source coordinates)
        Item {
            id: maskOverlayStage
            visible: root.maskMode
            x: contentArea.rm.x
            y: contentArea.rm.y
            width: contentArea.rm.w
            height: contentArea.rm.h
            z: 5

            Repeater {
                model: root.masks
                delegate: Rectangle {
                    id: maskRect
                    property real sc: contentArea.rm.scale
                    property bool isSelected: modelData.id === root.selectedMaskId
                    property bool activeAtPlayhead: {
                        if (!modelData.hasTimeRange)
                            return true
                        if (!root.playing)
                            return true
                        return root.currentSeconds >= modelData.start && root.currentSeconds <= modelData.end
                    }

                    x: modelData.x * sc
                    y: modelData.y * sc
                    width: Math.max(8, modelData.w * sc)
                    height: Math.max(8, modelData.h * sc)
                    radius: Math.min(3, theme.radius)
                    color: isSelected
                        ? Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.30)
                        : Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, activeAtPlayhead ? 0.18 : 0.06)
                    border.width: isSelected ? 2 : 1
                    border.color: isSelected ? root.accentColor : Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, activeAtPlayhead ? 0.85 : 0.35)
                    z: isSelected ? 4 : 3

                    Label {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: 3
                        text: "#" + (index + 1)
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: "#0e0e10"
                        padding: 2
                        background: Rectangle {
                            radius: 2
                            color: root.accentColor
                        }
                        visible: parent.width > 24 && parent.height > 18
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: root.interactive && root.maskMode
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            mouse.accepted = true
                            root.maskSelected(modelData.id)
                        }
                    }

                    Rectangle {
                        visible: maskRect.isSelected && root.interactive && root.maskMode
                        width: 18
                        height: 18
                        radius: 9
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: -6
                        color: "#d93025"
                        border.color: "#0e0e10"
                        border.width: 1
                        z: 6

                        Label {
                            anchors.centerIn: parent
                            text: "×"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: "#ffffff"
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                mouse.accepted = true
                                root.maskRemoveRequested(modelData.id)
                            }
                        }
                    }
                }
            }
        }

        // Per-pixel FX region overlay stage (shown in fxRegionMode at exact 1:1 source pixel coordinates)
        Item {
            id: fxOverlayStage
            visible: root.fxRegionMode
            x: contentArea.rm.x
            y: contentArea.rm.y
            width: contentArea.rm.w
            height: contentArea.rm.h
            z: 5

            Repeater {
                model: root.effectLayers
                delegate: Rectangle {
                    id: fxRect
                    visible: modelData.hasRegion
                    property real sc: contentArea.rm.scale
                    property bool isSelected: modelData.id === root.selectedFxLayerId
                    property bool activeAtPlayhead: {
                        if (!modelData.hasTimeRange)
                            return true
                        return root.currentSeconds >= modelData.start - 0.05 && root.currentSeconds <= modelData.end + 0.05
                    }

                    x: modelData.x * sc
                    y: modelData.y * sc
                    width: Math.max(8, modelData.w * sc)
                    height: Math.max(8, modelData.h * sc)
                    radius: Math.min(3, theme.radius)
                    color: isSelected
                        ? Qt.rgba(56 / 255, 189 / 255, 248 / 255, 0.28)
                        : Qt.rgba(56 / 255, 189 / 255, 248 / 255, activeAtPlayhead ? 0.16 : 0.05)
                    border.width: isSelected ? 2 : 1
                    border.color: isSelected
                        ? "#38bdf8"
                        : Qt.rgba(56 / 255, 189 / 255, 248 / 255, activeAtPlayhead ? 0.85 : 0.35)
                    z: isSelected ? 4 : 3

                    Label {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: 3
                        text: "#" + (index + 1) + " " + modelData.effect
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: "#0b1117"
                        padding: 2
                        background: Rectangle {
                            radius: 2
                            color: "#38bdf8"
                        }
                        visible: parent.width > 36 && parent.height > 18
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: root.interactive && root.fxRegionMode
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            mouse.accepted = true
                            root.fxLayerSelected(modelData.id)
                        }
                    }

                    Rectangle {
                        visible: fxRect.isSelected && root.interactive && root.fxRegionMode
                        width: 18
                        height: 18
                        radius: 9
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: -6
                        color: "#d93025"
                        border.color: "#0e0e10"
                        border.width: 1
                        z: 6

                        Label {
                            anchors.centerIn: parent
                            text: "×"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: "#ffffff"
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                mouse.accepted = true
                                root.fxLayerRemoveRequested(modelData.id)
                            }
                        }
                    }
                }
            }
        }

        // In-progress drag rectangle while drawing a mask or FX pixel region
        Rectangle {
            id: draftRect
            visible: drawArea.boxDragging
            x: Math.min(drawArea.startX, drawArea.curX)
            y: Math.min(drawArea.startY, drawArea.curY)
            width: Math.abs(drawArea.curX - drawArea.startX)
            height: Math.abs(drawArea.curY - drawArea.startY)
            color: root.fxRegionMode
                ? Qt.rgba(56 / 255, 189 / 255, 248 / 255, 0.24)
                : Qt.rgba(root.accentColor.r, root.accentColor.g, root.accentColor.b, 0.24)
            border.width: 2
            border.color: root.fxRegionMode ? "#38bdf8" : root.accentColor
            z: 7

            // Live pixel coordinates tooltip while dragging
            Rectangle {
                visible: draftRect.visible && contentArea.rm.scale > 0
                anchors.left: parent.left
                anchors.bottom: parent.top
                anchors.bottomMargin: 4
                radius: 3
                color: "#e6111116"
                border.color: root.fxRegionMode ? "#38bdf8" : root.accentColor
                border.width: 1
                implicitWidth: pxTipLbl.implicitWidth + 10
                implicitHeight: 18

                Label {
                    id: pxTipLbl
                    anchors.centerIn: parent
                    font.pixelSize: 10
                    font.family: "monospace"
                    color: "#f4f4f6"
                    text: {
                        var sc = Math.max(0.0001, contentArea.rm.scale)
                        var px = Math.max(0, Math.round((draftRect.x - contentArea.rm.x) / sc))
                        var py = Math.max(0, Math.round((draftRect.y - contentArea.rm.y) / sc))
                        var pw = Math.max(1, Math.round(draftRect.width / sc))
                        var ph = Math.max(1, Math.round(draftRect.height / sc))
                        return px + "," + py + " · " + pw + "×" + ph + " px"
                    }
                }
            }
        }

        // Unified interaction area: mask/FX region drawing in drawingMode, drag-to-reposition focal offset in Crop & Fill,
        // or click to play/pause preview.
        MouseArea {
            id: drawArea
            anchors.fill: parent
            enabled: root.interactive
            hoverEnabled: true
            preventStealing: true
            cursorShape: {
                if (root.drawingMode) return Qt.CrossCursor
                if (reframeDragging) return Qt.ClosedHandCursor
                if (root.canDragReframe) return Qt.OpenHandCursor
                return Qt.PointingHandCursor
            }
            z: 4

            property bool boxDragging: false
            property bool reframeDragging: false
            property bool movedEnough: false
            property real startX: 0
            property real startY: 0
            property real curX: 0
            property real curY: 0
            property real startReframeOffset: 0

            onPressed: function(mouse) {
                movedEnough = false
                if (root.drawingMode) {
                    var rm = contentArea.rm
                    startX = Math.max(rm.x, Math.min(rm.x + rm.w, mouse.x))
                    startY = Math.max(rm.y, Math.min(rm.y + rm.h, mouse.y))
                    curX = startX
                    curY = startY
                    boxDragging = true
                    return
                }
                startX = mouse.x
                startY = mouse.y
                startReframeOffset = root.reframeOffset
                reframeDragging = root.canDragReframe
            }

            onPositionChanged: function(mouse) {
                if (boxDragging) {
                    var rm = contentArea.rm
                    curX = Math.max(rm.x, Math.min(rm.x + rm.w, mouse.x))
                    curY = Math.max(rm.y, Math.min(rm.y + rm.h, mouse.y))
                    return
                }
                if (reframeDragging) {
                    var dx = mouse.x - startX
                    var dy = mouse.y - startY
                    if (Math.abs(dx) > 4 || Math.abs(dy) > 4)
                        movedEnough = true
                    if (!movedEnough)
                        return
                    var vm = contentArea.vm
                    var deltaOffset = 0.0
                    if (vm.overflowX > 2)
                        deltaOffset = -dx / (vm.overflowX * 0.5)
                    else if (vm.overflowY > 2)
                        deltaOffset = -dy / (vm.overflowY * 0.5)
                    if (Math.abs(deltaOffset) > 0.001) {
                        var next = Math.max(-1.0, Math.min(1.0, startReframeOffset + deltaOffset))
                        root.reframeOffsetDragged(next)
                    }
                }
            }

            onReleased: {
                if (boxDragging) {
                    boxDragging = false
                    var rw = Math.abs(curX - startX)
                    var rh = Math.abs(curY - startY)
                    if (rw < 4 || rh < 4) {
                        if (root.fxRegionMode)
                            root.fxLayerSelected("")
                        else
                            root.maskSelected("")
                        return
                    }
                    var rm = contentArea.rm
                    if (rm.scale <= 0)
                        return
                    var px = Math.round((Math.min(startX, curX) - rm.x) / rm.scale)
                    var py = Math.round((Math.min(startY, curY) - rm.y) / rm.scale)
                    var pw = Math.max(1, Math.round(rw / rm.scale))
                    var ph = Math.max(1, Math.round(rh / rm.scale))
                    if (root.fxRegionMode)
                        root.fxRegionCreated(px, py, pw, ph)
                    else
                        root.maskCreated(px, py, pw, ph)
                    return
                }
                var wasDrag = reframeDragging && movedEnough
                reframeDragging = false
                movedEnough = false
                if (!wasDrag)
                    root.togglePlayback()
            }

            onCanceled: {
                boxDragging = false
                reframeDragging = false
                movedEnough = false
            }
        }
    }

    // Floating status pill: "Original" (Compare) or "Rendered Preview"
    Rectangle {
        visible: !root.drawingMode && (root.compareOriginal || root.showingRenderedPreview)
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 10
        radius: Math.min(4, theme.radius)
        color: root.compareOriginal ? "#dd1f1a10" : "#dd111f18"
        border.color: root.compareOriginal ? root.accentColor : "#34d399"
        border.width: 1
        implicitWidth: modePillLbl.implicitWidth + 16
        implicitHeight: 24
        z: 8

        Label {
            id: modePillLbl
            anchors.centerIn: parent
            text: root.compareOriginal ? qsTr("Original") : qsTr("Rendered Preview")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            color: root.compareOriginal ? root.accentColor : "#86efac"
        }
    }

    // Floating badge when mask or FX pixel region drawing mode is active
    Rectangle {
        visible: root.drawingMode
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 8
        radius: Math.min(4, theme.radius)
        color: "#dd111116"
        border.color: root.fxRegionMode ? "#38bdf8" : root.accentColor
        border.width: 1
        implicitWidth: maskHint.implicitWidth + 16
        implicitHeight: 24
        z: 8

        Label {
            id: maskHint
            anchors.centerIn: parent
            text: root.fxRegionMode
                ? qsTr("Drag any pixel area to apply an effect · Esc to exit")
                : qsTr("Drag over logo or captions to mask · Esc to exit")
            font.pixelSize: 11
            color: "#f4f4f6"
        }
    }

    // Subtle playback / drag hint in bottom-left corner
    Rectangle {
        visible: !root.drawingMode && (root.playing || drawArea.containsMouse)
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 10
        radius: Math.min(4, theme.radius)
        color: "#cc111116"
        border.color: "#32323e"
        border.width: 1
        implicitWidth: playBadge.implicitWidth + 16
        implicitHeight: 24
        z: 7

        Label {
            id: playBadge
            anchors.centerIn: parent
            text: root.playing
                ? qsTr("■ Pause (Space)")
                : (root.canDragReframe ? qsTr("▶ Play (Space) · Drag to pan crop") : qsTr("▶ Play (Space)"))
            font.pixelSize: 11
            color: root.playing ? root.accentColor : "#e6e6eb"
        }
    }
}
