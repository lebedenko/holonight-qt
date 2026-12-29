pragma ComponentBehavior: Bound

import QtQuick
import Holonight.Core

Item {
    id: root

    enum IconState {
        Normal = 0,
        Muted = 1,
        Disabled = 2,
        Active = 3,
        Selected = 4
    }

    enum Rendering {
        Original = 0,
        Semantic = 1
    }

    property string name: ""
    property list<string> names: []
    property url source: ""

    property bool asynchronous: HnIconProvider.asynchronousByDefault
    property int size: 24
    property int iconState: HnIcon.Normal
    property int rendering: HnIcon.Semantic

    property var paletteContext: null
    property color accentColor: iconPalette.colors.Accent ?? HoloniightPalette.primary
    property color backgroundColor: iconPalette.colors.Background ?? HoloniightPalette.background
    property color highlightColor: iconPalette.colors.Highlight ?? HoloniightPalette.primary
    property color highlightedTextColor: iconPalette.colors.HighlightedText ?? HoloniightPalette.onPrimary
    property color positiveColor: HoloniightPalette.success
    property color neutralColor: HoloniightPalette.warning
    property color negativeColor: HoloniightPalette.error

    property var disabledAccentColor: iconPalette.colors.disabledExplicitAccent ? iconPalette.colors.disabledAccent : undefined
    property color disabledBackgroundColor: iconPalette.colors.disabledBackground ?? backgroundColor
    property color disabledHighlightColor: iconPalette.colors.disabledHighlight ?? highlightColor
    property color disabledHighlightedTextColor: iconPalette.colors.disabledHighlightedText ?? highlightedTextColor
    property var disabledPositiveColor
    property var disabledNeutralColor
    property var disabledNegativeColor

    HnIconPalette {
        id: iconPalette
        palette: root.paletteContext
    }

    readonly property bool hasContextForeground: iconPalette.colors.ExplicitText ?? false
    readonly property color contextForeground: iconPalette.colors.Text ?? HoloniightPalette.textSecondary

    property color normalColor: root.hasContextForeground ? root.contextForeground : HoloniightPalette.textSecondary
    property color mutedColor: iconPalette.colors.ExplicitText ? iconPalette.colors.Text : HoloniightPalette.textMuted
    property color disabledColor: iconPalette.colors.disabledExplicitText ? iconPalette.colors.disabledText : HoloniightPalette.textDisabled
    property color activeColor: iconPalette.colors.ExplicitText ? iconPalette.colors.Text : HoloniightPalette.primary

    readonly property bool _invalidInput: (Number(root.name.length > 0) + Number(root.names.length > 0)
                                          + Number(String(root.source).length > 0) > 1)
                                          || root.names.some(candidate => /[/:]/.test(candidate))
                                          || root.name.indexOf("/") >= 0 || root.name.indexOf(":") >= 0
                                          || (root.rendering !== HnIcon.Original && root.rendering !== HnIcon.Semantic)
                                          || (root.rendering === HnIcon.Semantic
                                              && String(root.source).startsWith("image://"))
    readonly property bool hasError: root._invalidInput || iconImage.status === Image.Error
    readonly property color resolvedColor: {
        switch (root.iconState) {
        case HnIcon.Muted: return root.mutedColor
        case HnIcon.Disabled: return root.disabledColor
        case HnIcon.Active: return root.activeColor
        default: return root.normalColor
        }
    }

    property string _completedId: ""
    property string _completedName: ""
    readonly property string resolvedName: {
        if (iconImage.status !== Image.Ready || root._invalidInput || String(root.source).length)
            return ""
        if (root.asynchronous)
            return root._request.id === root._completedId ? root._completedName : ""
        return root._request.name ?? ""
    }
    Connections {
        target: root.asynchronous ? HnIconProvider : null
        function onResolved(request: string, name: string) {
            if (request === root._request.id) {
                root._completedName = name
                root._completedId = request
            }
        }
    }

    readonly property url _renderSource: root._request.url ?? ""
    readonly property var _request: {
        if (root._invalidInput || (root.asynchronous && !root.visible))
            return ({})
        const input = root.name.length > 0 ? root.name : root.source
        if (String(input).length === 0 && !root.names.length)
            return ({})
        if (String(root.source).length && root.rendering === HnIcon.Original)
            return ({ url: root.source })
        return HnIconProvider.request(input, root.size, {
            names: root.names,
            color: root.resolvedColor, highlight: root.highlightColor,
            positive: root.positiveColor, neutral: root.neutralColor, negative: root.negativeColor,
            accent: root.accentColor, background: root.backgroundColor,
            highlightedText: root.highlightedTextColor,
            disabledColor: root.disabledColor,
            disabledAccent: root.disabledAccentColor,
            disabledBackground: root.disabledBackgroundColor,
            disabledHighlight: root.disabledHighlightColor,
            disabledHighlightedText: root.disabledHighlightedTextColor,
            disabledPositive: root.disabledPositiveColor, disabledNeutral: root.disabledNeutralColor,
            disabledNegative: root.disabledNegativeColor,
            state: root.iconState, revision: HoloniightPalette.revision,
            asynchronous: root.asynchronous,
            themeRevision: HnIconProvider.themeRevision,
            dpr: root.asynchronous && root.Window.window
                ? root.Window.window.devicePixelRatio : root.Screen.devicePixelRatio,
            semantic: root.rendering === HnIcon.Semantic
        })
    }

    implicitWidth: root.size
    implicitHeight: root.size

    Accessible.ignored: true

    Image {
        id: iconImage
        objectName: root.asynchronous ? "hnDeferredIconImage" : ""

        anchors.fill: parent
        asynchronous: root.asynchronous
        // The provider owns its content-revision cache. A deferred URL carries
        // request inputs and may resolve to new artwork when used again.
        cache: !root.asynchronous
        source: root._renderSource
        sourceSize.width: root.size
        sourceSize.height: root.size
        smooth: true
        visible: !root.hasError
    }
}
