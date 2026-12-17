pragma Singleton
import QtQuick

QtObject {
    id: theme

    property real uiScale: 1.15
    property real playerBarIconScale: 1.0
    property QtObject hoveredTrackDelegate: null

    // Persisted & live-bound theme inputs (bound from Main.qml)
    property string themePreset: "adaptive-glass"
    property string accentMode: "dynamic"
    property string customAccentColor: "#FA2D48"
    property color trackColor: Qt.rgba(0, 0, 0, 0)
    property bool hasTrackColor: false

    function px(base) {
        return Math.round(base * uiScale)
    }

    function barPx(base) {
        return Math.round(base * uiScale * playerBarIconScale)
    }

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a)
    }

    function mixColors(baseColor, tintColor, weight) {
        const w = Math.max(0.0, Math.min(1.0, weight))
        const inv = 1.0 - w
        return Qt.rgba(
            baseColor.r * inv + tintColor.r * w,
            baseColor.g * inv + tintColor.g * w,
            baseColor.b * inv + tintColor.b * w,
            1.0
        )
    }

    function isValidHex(str) {
        return /^#[0-9A-Fa-f]{6}$/.test(str || "")
    }

    function safeAccentColor(c, darkBg) {
        if (!c || c.a <= 0) {
            return systemHighlight
        }
        if (c.hslSaturation < 0.10) {
            return darkBg ? "#E4E6EC" : "#2D3340"
        }
        const sat = Math.max(0.45, Math.min(0.88, c.hslSaturation))
        const light = darkBg
                      ? Math.max(0.56, Math.min(0.72, c.hslLightness))
                      : Math.max(0.32, Math.min(0.48, c.hslLightness))
        return Qt.hsla(c.hslHue, sat, light, 1.0)
    }

    readonly property SystemPalette _pal: SystemPalette {
        colorGroup: SystemPalette.Active
    }

    // Native KDE palette snapshots (useful both for native-kde preset & Settings previews)
    readonly property color systemWindow: (_pal.window && _pal.window.a > 0) ? _pal.window : "#202328"
    readonly property color systemBase: (_pal.base && _pal.base.a > 0) ? _pal.base : "#1B1E23"
    readonly property color systemAltBase: (_pal.alternateBase && _pal.alternateBase.a > 0) ? _pal.alternateBase : "#272B33"
    readonly property color systemText: (_pal.windowText && _pal.windowText.a > 0) ? _pal.windowText : "#F2F4F8"
    readonly property color systemHighlight: (_pal.highlight && _pal.highlight.a > 0) ? _pal.highlight : "#3DAEE9"

    readonly property string preset: (themePreset === "neutral-charcoal"
                                      || themePreset === "oled-black"
                                      || themePreset === "native-kde")
                                     ? themePreset
                                     : "adaptive-glass"

    readonly property bool isGlass: preset === "adaptive-glass"
    readonly property bool isOled: preset === "oled-black"
    readonly property bool isNative: preset === "native-kde"
    readonly property bool isDark: isNative ? (systemWindow.hslLightness < 0.5) : true

    readonly property color _ambientBase: {
        if (!hasTrackColor || !trackColor || trackColor.a <= 0) {
            return systemHighlight
        }
        if (trackColor.hslSaturation < 0.08) {
            return isDark ? "#525866" : "#8890A0"
        }
        const sat = Math.max(0.25, Math.min(0.78, trackColor.hslSaturation))
        const light = Math.max(0.38, Math.min(0.58, trackColor.hslLightness))
        return Qt.hsla(trackColor.hslHue, sat, light, 1.0)
    }

    // Target surface colors per preset
    readonly property color _bgSidebar: {
        if (isOled) return "#000000"
        if (isNative) return isDark ? Qt.darker(systemWindow, 1.12) : Qt.darker(systemWindow, 1.03)
        if (isGlass) return hasTrackColor ? mixColors("#0E0E10", _ambientBase, 0.08) : "#0E0E10"
        return "#0B0B0C"
    }

    readonly property color _bgCanvas: {
        if (isOled) return "#000000"
        if (isNative) return systemWindow
        if (isGlass) return hasTrackColor ? mixColors("#121214", _ambientBase, 0.06) : "#121214"
        return "#121214"
    }

    readonly property color _bgSurface: {
        if (isOled) return "#0D0D0F"
        if (isNative) return systemBase
        if (isGlass) return hasTrackColor ? mixColors("#1A1A1D", _ambientBase, 0.07) : "#1A1A1D"
        return "#1A1A1D"
    }

    readonly property color _bgElevated: {
        if (isOled) return "#17171B"
        if (isNative) return systemAltBase
        if (isGlass) return hasTrackColor ? mixColors("#232328", _ambientBase, 0.09) : "#232328"
        return "#242428"
    }

    readonly property color _bgCard: {
        if (isOled) return "#0D0D0F"
        if (isNative) return systemBase
        if (isGlass) return hasTrackColor ? mixColors("#19191D", _ambientBase, 0.06) : "#19191D"
        return "#18181B"
    }

    readonly property color _bgCardHover: {
        if (isOled) return "#16161A"
        if (isNative) return mixColors(systemBase, systemHighlight, 0.08)
        if (isGlass) return hasTrackColor ? mixColors("#24242A", _ambientBase, 0.10) : "#24242A"
        return "#222226"
    }

    readonly property color _textPrimary: isNative ? systemText : "#F5F5F7"
    readonly property color _textSecondary: isNative
                                            ? withAlpha(systemText, isDark ? 0.72 : 0.68)
                                            : "#A1A1AA"
    readonly property color _textMuted: isNative
                                        ? withAlpha(systemText, isDark ? 0.48 : 0.50)
                                        : "#71717A"

    readonly property color _accentTarget: {
        if (accentMode === "system") {
            return systemHighlight
        }
        if (accentMode === "custom") {
            return isValidHex(customAccentColor) ? Qt.color(customAccentColor) : "#FA2D48"
        }
        return hasTrackColor ? safeAccentColor(trackColor, isDark) : systemHighlight
    }

    // Smoothly animated public color tokens
    property color bgSidebar: _bgSidebar
    property color bgCanvas: _bgCanvas
    property color bgSurface: _bgSurface
    property color bgElevated: _bgElevated
    property color bgCard: _bgCard
    property color bgCardHover: _bgCardHover
    property color textPrimary: _textPrimary
    property color textSecondary: _textSecondary
    property color textMuted: _textMuted
    property color accent: _accentTarget
    property color ambientColor: _ambientBase

    Behavior on bgSidebar { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on bgCanvas { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on bgSurface { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on bgElevated { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on bgCard { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on bgCardHover { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on textPrimary { ColorAnimation { duration: 280; easing.type: Easing.OutCubic } }
    Behavior on textSecondary { ColorAnimation { duration: 280; easing.type: Easing.OutCubic } }
    Behavior on textMuted { ColorAnimation { duration: 280; easing.type: Easing.OutCubic } }
    Behavior on accent { ColorAnimation { duration: 360; easing.type: Easing.OutCubic } }
    Behavior on ambientColor { ColorAnimation { duration: 480; easing.type: Easing.OutCubic } }

    // Derived accent shades
    readonly property color accentHover: Qt.lighter(accent, 1.12)
    readonly property color accentPressed: Qt.darker(accent, 1.14)
    readonly property color accentSubtle: withAlpha(accent, isDark ? 0.16 : 0.14)
    readonly property color accentOutline: withAlpha(accent, 0.44)
    readonly property color accentGlow: withAlpha(accent, 0.28)
    readonly property color onAccent: ((0.299 * accent.r + 0.587 * accent.g + 0.114 * accent.b) > 0.58)
                                     ? "#10131A"
                                     : "#FFFFFF"

    // Whisper-thin hairlines & non-boxy tonal/glass overlays
    readonly property color hairline: isOled
                                      ? Qt.rgba(1, 1, 1, 0.11)
                                      : (isDark ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(0, 0, 0, 0.07))
    readonly property color border: isOled
                                    ? Qt.rgba(1, 1, 1, 0.11)
                                    : (isDark ? Qt.rgba(1, 1, 1, 0.065) : Qt.rgba(0, 0, 0, 0.085))
    readonly property color borderStrong: isOled
                                          ? Qt.rgba(1, 1, 1, 0.18)
                                          : (isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.14))
    readonly property color windowBorder: isDark ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(0, 0, 0, 0.14)

    readonly property color glassSurface: isGlass
                                          ? Qt.rgba(1, 1, 1, 0.055)
                                          : (isDark ? Qt.rgba(1, 1, 1, 0.045) : Qt.rgba(0, 0, 0, 0.045))
    readonly property color glassElevated: isGlass
                                           ? Qt.rgba(1, 1, 1, 0.095)
                                           : (isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.075))
    readonly property color glassPanel: isGlass
                                        ? withAlpha(bgSurface, 0.72)
                                        : withAlpha(bgSurface, isDark ? 0.92 : 0.96)
    readonly property color shadowColor: isDark ? Qt.rgba(0, 0, 0, 0.52) : Qt.rgba(0, 0, 0, 0.16)
    readonly property real ambientStrength: isGlass ? 1.0 : (isOled ? 0.35 : (isNative ? (isDark ? 0.45 : 0.25) : 0.45))

    // Interaction & progress tokens
    readonly property color hoverOverlay: isDark ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(0, 0, 0, 0.045)
    readonly property color hoverOverlayStrong: isDark ? Qt.rgba(1, 1, 1, 0.095) : Qt.rgba(0, 0, 0, 0.075)
    readonly property color trackRail: isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.13)
    readonly property color trackBuffer: isDark ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(0, 0, 0, 0.22)
    readonly property color scrimBottom: Qt.rgba(0, 0, 0, 0.65)
    readonly property color danger: isDark ? "#F36B6B" : "#C93B3B"
    readonly property color anonymousAccent: isDark ? "#F5A623" : "#C97A00"
    readonly property color anonymousSubtle: withAlpha(anonymousAccent, isDark ? 0.16 : 0.14)
    readonly property color anonymousOutline: withAlpha(anonymousAccent, 0.48)

    // Radii (softer Cider proportions)
    readonly property int windowRadius: 10
    readonly property int radiusControl: 6
    readonly property int radiusCard: 10
    readonly property int radiusNav: 10
    readonly property int radiusArtworkLg: 14
    readonly property int radiusPill: 999

    // Motion
    readonly property int durFast: 120
    readonly property int durNormal: 160
    readonly property int durSlow: 200
    readonly property int easeStandard: Easing.OutCubic

    // Typography scale (reactive to uiScale)
    readonly property int fontXs: Math.max(10, Math.round(11 * uiScale))
    readonly property int fontSm: Math.max(11, Math.round(12 * uiScale))
    readonly property int fontBody: Math.max(12, Math.round(13 * uiScale))
    readonly property int fontSubhead: Math.max(13, Math.round(14 * uiScale))
    readonly property int fontHeading: Math.max(16, Math.round(20 * uiScale))
    readonly property int fontDisplay: Math.max(20, Math.round(26 * uiScale))

    // Scaled layout & control dimensions
    readonly property int headerHeight: Math.round(48 * uiScale)
    readonly property int sidebarWidth: Math.round(224 * uiScale)
    readonly property int sidebarCollapsedWidth: Math.round(58 * uiScale)
    readonly property int navItemHeight: Math.round(34 * uiScale)
    readonly property int playerBarHeight: Math.round(78 * uiScale * Math.max(1.0, 1.0 + (playerBarIconScale - 1.0) * 0.45))
    readonly property int trackRowHeight: Math.round(60 * uiScale)
    readonly property int trackThumbSize: Math.round(44 * uiScale)
    readonly property int cardWidth: Math.round(182 * uiScale)
    readonly property int cardHeight: Math.round(244 * uiScale)
    readonly property int moodCardHeight: Math.round(58 * uiScale)
    readonly property int iconSm: Math.round(14 * uiScale)
    readonly property int iconMd: Math.round(16 * uiScale)
    readonly property int iconLg: Math.round(18 * uiScale)
}
