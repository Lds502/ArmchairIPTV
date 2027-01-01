import QtQuick
import QtQuick.Window

// Three places the focus can be, moved with Left / Right:
//   level 2  text rail  |  groups  |  (guide pushed off to the right)
//   level 1  icon rail  |  groups  |  guide (partly visible)
//   level 0  the guide (or poster grid) alone, full width
Window {
    id: root
    width: 1280
    height: 720
    visible: true
    visibility: startFullscreen ? Window.FullScreen : Window.Windowed
    color: root.th.bg
    title: "ArmchairIPTV"

    // ---- themes (chosen in Settings, remembered) ---------------------------
    readonly property var themeNames: ["graphite", "midnight", "oled", "ember", "violet", "forest", "ocean", "crimson", "rose", "contrast", "light", "paper", "nord", "dracula", "gruvbox", "solardark", "mocha", "tokyo", "rosepine", "onedark", "everforest", "kanagawa", "synthwave", "amber", "espresso", "aurora", "latte", "solarlight", "sand", "sky", "dawn", "monokai", "ayudark", "ayumirage", "material", "palenight", "oceanic", "cobalt", "nightowl", "zenburn", "tomorrow", "horizon", "moonlight", "poimandres", "vesper", "carbon", "sunset", "lava", "neon", "matrix", "cyber", "bubblegum", "cocoa", "tealdeep", "jade", "midgold", "githublight", "gruvlight", "ayulight", "dawnrose", "mintlight", "lavender", "cinema", "royal", "coral", "toxic", "steel", "mars", "mono", "blueprint", "arctic", "sakura", "sepia", "lagoon", "sunrise", "custom"]
    readonly property var themes: ({
        graphite: { name: "Graphite", bg: "#121214", bgAlt: "#0a0a0b", bgClear: "#00121214",
            text: "#ececf0", text2: "#c5c5cd", muted: "#8f8f9b", faint: "#686873", line: "#34343c",
            cell: "#1c1c20", cellLo: "#1a1a1e", cellHi: "#2a2a30", surface: "#26262b", field: "#1b1b1f",
            accent: "#58a6ff", sel: "#ececf0", popup: "#f21a1a1e", toastBg: "#f0111113", warn: "#ff8a80" },
        midnight: { name: "Midnight", bg: "#0d1220", bgAlt: "#0a0f1c", bgClear: "#000d1220",
            text: "#e6edf3", text2: "#c9d3e6", muted: "#8b97b2", faint: "#6e7a96", line: "#34425f",
            cell: "#1d2740", cellLo: "#16203a", cellHi: "#2f3d5c", surface: "#243049", field: "#1a2236",
            accent: "#4cc2ff", sel: "#e9eef8", popup: "#f2101728", toastBg: "#e60a0f1c", warn: "#ff8a80" },
        oled: { name: "OLED black", bg: "#000000", bgAlt: "#000000", bgClear: "#00000000",
            text: "#f2f2f2", text2: "#cfcfcf", muted: "#8a8a8a", faint: "#5f5f5f", line: "#2b2b2b",
            cell: "#121212", cellLo: "#101010", cellHi: "#202020", surface: "#1a1a1a", field: "#0f0f0f",
            accent: "#4cc2ff", sel: "#f2f2f2", popup: "#f2111111", toastBg: "#f0000000", warn: "#ff8a80" },
        ember: { name: "Ember", bg: "#15110e", bgAlt: "#0d0a08", bgClear: "#0015110e",
            text: "#f1ebe4", text2: "#d1c7bc", muted: "#998d80", faint: "#6f655b", line: "#3b322a",
            cell: "#211a15", cellLo: "#1d1713", cellHi: "#30261f", surface: "#2a211b", field: "#1c1612",
            accent: "#ff9f43", sel: "#f1ebe4", popup: "#f2201914", toastBg: "#f0120e0b", warn: "#ff8a80" },
        violet: { name: "Violet", bg: "#110f17", bgAlt: "#0a090e", bgClear: "#00110f17",
            text: "#ece9f4", text2: "#c8c2d8", muted: "#9189a8", faint: "#6a6382", line: "#353048",
            cell: "#1c1928", cellLo: "#181523", cellHi: "#2a2540", surface: "#252036", field: "#1a1726",
            accent: "#a78bfa", sel: "#ece9f4", popup: "#f2191625", toastBg: "#f0100e16", warn: "#ff8a80" },
        forest: { name: "Forest", bg: "#0e1511", bgAlt: "#080d0a", bgClear: "#000e1511",
            text: "#e8f1ea", text2: "#c3d2c7", muted: "#8aa08f", faint: "#66796b", line: "#2c3d31",
            cell: "#18231c", cellLo: "#141d18", cellHi: "#25352b", surface: "#1f2e25", field: "#131b16",
            accent: "#4ade80", sel: "#e8f1ea", popup: "#f2121a15", toastBg: "#f0090e0b", warn: "#ff8a80" },
        ocean: { name: "Ocean", bg: "#0b1618", bgAlt: "#060e10", bgClear: "#000b1618",
            text: "#e4f2f2", text2: "#bdd6d7", muted: "#84a3a6", faint: "#617d80", line: "#274247",
            cell: "#142428", cellLo: "#101d20", cellHi: "#1f3a40", surface: "#1a3035", field: "#0f1c1f",
            accent: "#2dd4bf", sel: "#e4f2f2", popup: "#f20e1b1e", toastBg: "#f007100f", warn: "#ff8a80" },
        crimson: { name: "Crimson", bg: "#180d0f", bgAlt: "#0f0709", bgClear: "#00180d0f",
            text: "#f4e9ea", text2: "#d6bfc2", muted: "#a08589", faint: "#765f63", line: "#40262b",
            cell: "#241518", cellLo: "#1f1114", cellHi: "#352024", surface: "#2c1a1e", field: "#1c1114",
            accent: "#ff5a5f", sel: "#f4e9ea", popup: "#f2201316", toastBg: "#f00e0709", warn: "#ffb4a8" },
        rose: { name: "Rose", bg: "#170e14", bgAlt: "#0e080c", bgClear: "#00170e14",
            text: "#f5e9f0", text2: "#d8c0cf", muted: "#a3879a", faint: "#7b6074", line: "#40283a",
            cell: "#23151e", cellLo: "#1e111a", cellHi: "#352030", surface: "#2c1a27", field: "#1b1119",
            accent: "#f472b6", sel: "#f5e9f0", popup: "#f21f121a", toastBg: "#f00d070b", warn: "#ff8a80" },
        contrast: { name: "High contrast", bg: "#000000", bgAlt: "#000000", bgClear: "#00000000",
            text: "#ffffff", text2: "#ffffff", muted: "#d0d0d0", faint: "#a0a0a0", line: "#8a8a8a",
            cell: "#101010", cellLo: "#0a0a0a", cellHi: "#262626", surface: "#1c1c1c", field: "#000000",
            accent: "#ffe600", sel: "#ffe600", popup: "#f2000000", toastBg: "#f0000000", warn: "#ff9a8a" },
        light: { name: "Light", bg: "#f3f4f7", bgAlt: "#e6e8ee", bgClear: "#00f3f4f7",
            text: "#15171c", text2: "#363944", muted: "#5d6270", faint: "#8a8f9c", line: "#c9cdd6",
            cell: "#e3e6ec", cellLo: "#e9ecf1", cellHi: "#d5d9e2", surface: "#dfe2e9", field: "#ffffff",
            accent: "#0b63d6", sel: "#15171c", popup: "#f2ffffff", toastBg: "#f0ffffff", warn: "#c62828" },
        paper: { name: "Paper", bg: "#f5efe3", bgAlt: "#ebe3d3", bgClear: "#00f5efe3",
            text: "#2a2118", text2: "#4a3f33", muted: "#7a6c5b", faint: "#a39682", line: "#d5c9b3",
            cell: "#e8dfcc", cellLo: "#ece4d3", cellHi: "#ddd2ba", surface: "#e4dac4", field: "#fbf7ee",
            accent: "#b4531a", sel: "#2a2118", popup: "#f2fbf7ee", toastBg: "#f0fbf7ee", warn: "#b3261e" },
        nord: { name: "Nord", bg: "#2e3440", bgAlt: "#272c36", bgClear: "#002e3440",
            text: "#eceff4", text2: "#c6cad0", muted: "#969ba3", faint: "#70757f", line: "#494e59",
            cell: "#393f4b", cellLo: "#353b46", cellHi: "#494e59", surface: "#414752", field: "#20242d",
            accent: "#88c0d0", sel: "#eceff4", popup: "#f22e3440", toastBg: "#f0272c36", warn: "#ff8a80" },
        dracula: { name: "Dracula", bg: "#282a36", bgAlt: "#21222c", bgClear: "#00282a36",
            text: "#f8f8f2", text2: "#cecfcc", muted: "#9a9b9d", faint: "#717278", line: "#454750",
            cell: "#343641", cellLo: "#2f313d", cellHi: "#454750", surface: "#3d3f49", field: "#1c1d26",
            accent: "#bd93f9", sel: "#f8f8f2", popup: "#f2282a36", toastBg: "#f021222c", warn: "#ff8a80" },
        gruvbox: { name: "Gruvbox (dark)", bg: "#282828", bgAlt: "#1d2021", bgClear: "#00282828",
            text: "#ebdbb2", text2: "#c4b796", muted: "#938a74", faint: "#6c6758", line: "#43413b",
            cell: "#343330", cellLo: "#2f2e2d", cellHi: "#43413b", surface: "#3c3a36", field: "#1c1c1c",
            accent: "#fabd2f", sel: "#ebdbb2", popup: "#f2282828", toastBg: "#f01d2021", warn: "#ff8a80" },
        solardark: { name: "Solarized (dark)", bg: "#002b36", bgAlt: "#00212b", bgClear: "#00002b36",
            text: "#93a1a1", text2: "#76898c", muted: "#516c71", faint: "#33545b", line: "#153c45",
            cell: "#09323c", cellLo: "#052f3a", cellHi: "#153c45", surface: "#0f3741", field: "#001e26",
            accent: "#2aa198", sel: "#93a1a1", popup: "#f2002b36", toastBg: "#f000212b", warn: "#ff8a80" },
        mocha: { name: "Catppuccin (mocha)", bg: "#1e1e2e", bgAlt: "#181825", bgClear: "#001e1e2e",
            text: "#cdd6f4", text2: "#aab1cc", muted: "#7e839b", faint: "#5b5e73", line: "#36384a",
            cell: "#28293a", cellLo: "#242435", cellHi: "#36384a", surface: "#303042", field: "#151520",
            accent: "#cba6f7", sel: "#cdd6f4", popup: "#f21e1e2e", toastBg: "#f0181825", warn: "#ff8a80" },
        tokyo: { name: "Tokyo Night", bg: "#1a1b26", bgAlt: "#16161e", bgClear: "#001a1b26",
            text: "#c0caf5", text2: "#9fa7cc", muted: "#757b98", faint: "#54586e", line: "#313443",
            cell: "#242632", cellLo: "#20212d", cellHi: "#313443", surface: "#2b2c3b", field: "#12131b",
            accent: "#7aa2f7", sel: "#c0caf5", popup: "#f21a1b26", toastBg: "#f016161e", warn: "#ff8a80" },
        rosepine: { name: "Rosé Pine", bg: "#191724", bgAlt: "#16141f", bgClear: "#00191724",
            text: "#e0def4", text2: "#b8b6ca", muted: "#868496", faint: "#5f5d6d", line: "#353341",
            cell: "#252330", cellLo: "#201e2b", cellHi: "#353341", surface: "#2d2b39", field: "#121019",
            accent: "#ebbcba", sel: "#e0def4", popup: "#f2191724", toastBg: "#f016141f", warn: "#ff8a80" },
        onedark: { name: "One Dark", bg: "#282c34", bgAlt: "#21252b", bgClear: "#00282c34",
            text: "#abb2bf", text2: "#9197a3", muted: "#707680", faint: "#565b65", line: "#3a3f47",
            cell: "#30343c", cellLo: "#2d3139", cellHi: "#3a3f47", surface: "#353942", field: "#1c1f24",
            accent: "#61afef", sel: "#abb2bf", popup: "#f2282c34", toastBg: "#f021252b", warn: "#ff8a80" },
        everforest: { name: "Everforest", bg: "#2d353b", bgAlt: "#232a2e", bgClear: "#002d353b",
            text: "#d3c6aa", text2: "#b2a994", muted: "#888578", faint: "#676862", line: "#44494b",
            cell: "#373e42", cellLo: "#333a3f", cellHi: "#44494b", surface: "#3e4446", field: "#202529",
            accent: "#a7c080", sel: "#d3c6aa", popup: "#f22d353b", toastBg: "#f0232a2e", warn: "#ff8a80" },
        kanagawa: { name: "Kanagawa", bg: "#1f1f28", bgAlt: "#16161d", bgClear: "#001f1f28",
            text: "#dcd7ba", text2: "#b6b29d", muted: "#878478", faint: "#615f5b", line: "#39393c",
            cell: "#2a2a31", cellLo: "#26252d", cellHi: "#39393c", surface: "#323137", field: "#16161c",
            accent: "#7e9cd8", sel: "#dcd7ba", popup: "#f21f1f28", toastBg: "#f016161d", warn: "#ff8a80" },
        synthwave: { name: "Synthwave", bg: "#241b2f", bgAlt: "#1a1423", bgClear: "#00241b2f",
            text: "#f4eefc", text2: "#cac4d3", muted: "#968fa0", faint: "#6d6577", line: "#41394c",
            cell: "#30283b", cellLo: "#2b2236", cellHi: "#41394c", surface: "#393044", field: "#191321",
            accent: "#ff7edb", sel: "#f4eefc", popup: "#f2241b2f", toastBg: "#f01a1423", warn: "#ff8a80" },
        amber: { name: "Amber terminal", bg: "#0d0a00", bgAlt: "#080600", bgClear: "#000d0a00",
            text: "#ffb000", text2: "#cf8f00", muted: "#926500", faint: "#624400", line: "#2f2100",
            cell: "#1c1400", cellLo: "#151000", cellHi: "#2f2100", surface: "#251b00", field: "#090700",
            accent: "#ffb000", sel: "#ffb000", popup: "#f20d0a00", toastBg: "#f0080600", warn: "#ff8a80" },
        espresso: { name: "Espresso", bg: "#1f1612", bgAlt: "#150f0c", bgClear: "#001f1612",
            text: "#e8d9c9", text2: "#c0b2a4", muted: "#8e8177", faint: "#655a52", line: "#3b312c",
            cell: "#2b221d", cellLo: "#261d18", cellHi: "#3b312c", surface: "#332a24", field: "#160f0d",
            accent: "#d9a066", sel: "#e8d9c9", popup: "#f21f1612", toastBg: "#f0150f0c", warn: "#ff8a80" },
        aurora: { name: "Aurora", bg: "#14152b", bgAlt: "#0f1022", bgClear: "#0014152b",
            text: "#e6e8ff", text2: "#bcbed5", muted: "#8889a0", faint: "#5e5f75", line: "#313349",
            cell: "#212238", cellLo: "#1b1c32", cellHi: "#313349", surface: "#292a40", field: "#0e0f1e",
            accent: "#8fa3ff", sel: "#e6e8ff", popup: "#f214152b", toastBg: "#f00f1022", warn: "#ff8a80" },
        latte: { name: "Catppuccin (latte)", bg: "#eff1f5", bgAlt: "#e6e9ef", bgClear: "#00eff1f5",
            text: "#4c4f69", text2: "#6d6f85", muted: "#8d90a1", faint: "#b6b8c4", line: "#d8dae1",
            cell: "#e5e7ed", cellLo: "#e9ebf0", cellHi: "#d8dae1", surface: "#dfe1e7", field: "#f9fafc",
            accent: "#8839ef", sel: "#4c4f69", popup: "#f2eff1f5", toastBg: "#f0e6e9ef", warn: "#c62828" },
        solarlight: { name: "Solarized (light)", bg: "#fdf6e3", bgAlt: "#eee8d5", bgClear: "#00fdf6e3",
            text: "#586e75", text2: "#79898b", muted: "#9aa4a1", faint: "#c3c6bc", line: "#e6e3d4",
            cell: "#f3eedc", cellLo: "#f7f1df", cellHi: "#e6e3d4", surface: "#ece8d8", field: "#fefcf5",
            accent: "#268bd2", sel: "#586e75", popup: "#f2fdf6e3", toastBg: "#f0eee8d5", warn: "#c62828" },
        sand: { name: "Sand", bg: "#efe6d4", bgAlt: "#e3d8c2", bgClear: "#00efe6d4",
            text: "#3b3224", text2: "#5f5647", muted: "#837a6a", faint: "#b0a796", line: "#d6cdbb",
            cell: "#e4dbc9", cellLo: "#e9e0ce", cellHi: "#d6cdbb", surface: "#ddd4c2", field: "#f9f6f0",
            accent: "#b7791f", sel: "#3b3224", popup: "#f2efe6d4", toastBg: "#f0e3d8c2", warn: "#c62828" },
        sky: { name: "Sky", bg: "#e8f1fb", bgAlt: "#d9e7f6", bgClear: "#00e8f1fb",
            text: "#12263f", text2: "#3d4f65", muted: "#68778a", faint: "#9daab9", line: "#cad5e1",
            cell: "#dbe5f0", cellLo: "#e1eaf4", cellHi: "#cad5e1", surface: "#d3dde8", field: "#f7fafe",
            accent: "#1e73d8", sel: "#12263f", popup: "#f2e8f1fb", toastBg: "#f0d9e7f6", warn: "#c62828" },
        dawn: { name: "Dawn", bg: "#fbeff0", bgAlt: "#f2e1e3", bgClear: "#00fbeff0",
            text: "#3b2328", text2: "#614c50", muted: "#887578", faint: "#b8a8aa", line: "#e0d2d4",
            cell: "#efe3e4", cellLo: "#f4e8e9", cellHi: "#e0d2d4", surface: "#e8dbdc", field: "#fef9fa",
            accent: "#d6456b", sel: "#3b2328", popup: "#f2fbeff0", toastBg: "#f0f2e1e3", warn: "#c62828" },
        custom: { name: "Custom", bg: "#121214", bgAlt: "#0a0a0b", bgClear: "#00121214",
            text: "#ececf0", text2: "#c5c5cd", muted: "#8f8f9b", faint: "#686873", line: "#34343c",
            cell: "#1c1c20", cellLo: "#1a1a1e", cellHi: "#2a2a30", surface: "#26262b", field: "#1b1b1f",
            accent: "#58a6ff", sel: "#ececf0", popup: "#f21a1a1e", toastBg: "#f0111113", warn: "#ff8a80" },
        monokai: { name: "Monokai", bg: "#272822", bgAlt: "#1b1c18", bgClear: "#00272822",
            text: "#f8f8f2", text2: "#cecec8", muted: "#90908a", faint: "#70716b", line: "#4a4a45",
            cell: "#32332d", cellLo: "#2f302a", cellHi: "#41423d", surface: "#383934", field: "#191a16",
            accent: "#a6e22e", sel: "#f8f8f2", popup: "#f2272822", toastBg: "#f01b1c18", warn: "#ff8a80" },
        ayudark: { name: "Ayu (dark)", bg: "#0b0e14", bgAlt: "#080a0e", bgClear: "#000b0e14",
            text: "#bfbdb6", text2: "#9b9a96", muted: "#656665", faint: "#4a4b4d", line: "#32353a",
            cell: "#171a20", cellLo: "#14161c", cellHi: "#282b30", surface: "#1f2127", field: "#07090d",
            accent: "#e6b450", sel: "#bfbdb6", popup: "#f20b0e14", toastBg: "#f0080a0e", warn: "#ff8a80" },
        ayumirage: { name: "Ayu (mirage)", bg: "#1f2430", bgAlt: "#161922", bgClear: "#001f2430",
            text: "#cccac2", text2: "#a9a9a5", muted: "#767779", faint: "#5c5e63", line: "#434751",
            cell: "#2a2f3a", cellLo: "#272c37", cellHi: "#3a3e49", surface: "#313641", field: "#14171f",
            accent: "#ffcc66", sel: "#cccac2", popup: "#f21f2430", toastBg: "#f0161922", warn: "#ff8a80" },
        material: { name: "Material", bg: "#263238", bgAlt: "#1b2327", bgClear: "#00263238",
            text: "#eeffff", text2: "#c6d6d7", muted: "#8a989c", faint: "#6c7a7e", line: "#495358",
            cell: "#313c42", cellLo: "#2e393f", cellHi: "#404b50", surface: "#374248", field: "#192024",
            accent: "#80cbc4", sel: "#eeffff", popup: "#f2263238", toastBg: "#f01b2327", warn: "#ff8a80" },
        palenight: { name: "Palenight", bg: "#292d3e", bgAlt: "#1d202b", bgClear: "#00292d3e",
            text: "#a6accd", text2: "#8d93b0", muted: "#686c86", faint: "#555970", line: "#4b4f5d",
            cell: "#343848", cellLo: "#303445", cellHi: "#434655", surface: "#3a3e4d", field: "#1b1d28",
            accent: "#c792ea", sel: "#a6accd", popup: "#f2292d3e", toastBg: "#f01d202b", warn: "#ff8a80" },
        oceanic: { name: "Oceanic Next", bg: "#1b2b34", bgAlt: "#131e24", bgClear: "#001b2b34",
            text: "#d8dee9", text2: "#b2bac5", muted: "#7a848e", faint: "#5d6a73", line: "#3f4d54",
            cell: "#26363e", cellLo: "#23323b", cellHi: "#36444c", surface: "#2d3c44", field: "#121c22",
            accent: "#6699cc", sel: "#d8dee9", popup: "#f21b2b34", toastBg: "#f0131e24", warn: "#ff8a80" },
        cobalt: { name: "Cobalt", bg: "#193549", bgAlt: "#122533", bgClear: "#00193549",
            text: "#ffffff", text2: "#d1d7db", muted: "#8c9aa4", faint: "#6a7c89", line: "#3e5566",
            cell: "#243f52", cellLo: "#213c4f", cellHi: "#354d5f", surface: "#2b4558", field: "#10222f",
            accent: "#ffc600", sel: "#ffffff", popup: "#f2193549", toastBg: "#f0122533", warn: "#ff8a80" },
        nightowl: { name: "Night Owl", bg: "#011627", bgAlt: "#010f1b", bgClear: "#00011627",
            text: "#d6deeb", text2: "#abb6c4", muted: "#6c7a89", faint: "#4c5c6c", line: "#2a3b4a",
            cell: "#0e2232", cellLo: "#0a1e2f", cellHi: "#1f3241", surface: "#152938", field: "#010e19",
            accent: "#82aaff", sel: "#d6deeb", popup: "#f2011627", toastBg: "#f0010f1b", warn: "#ff8a80" },
        zenburn: { name: "Zenburn", bg: "#3f3f3f", bgAlt: "#2c2c2c", bgClear: "#003f3f3f",
            text: "#dcdccc", text2: "#bdbdb0", muted: "#8e8e86", faint: "#767670", line: "#5e5e5e",
            cell: "#494949", cellLo: "#464646", cellHi: "#565656", surface: "#4e4e4e", field: "#292929",
            accent: "#f0dfaf", sel: "#dcdccc", popup: "#f23f3f3f", toastBg: "#f02c2c2c", warn: "#ff8a80" },
        tomorrow: { name: "Tomorrow Night", bg: "#1d1f21", bgAlt: "#141617", bgClear: "#001d1f21",
            text: "#c5c8c6", text2: "#a3a6a5", muted: "#717474", faint: "#585a5b", line: "#414345",
            cell: "#282a2c", cellLo: "#252729", cellHi: "#383a3c", surface: "#2f3133", field: "#131415",
            accent: "#81a2be", sel: "#c5c8c6", popup: "#f21d1f21", toastBg: "#f0141617", warn: "#ff8a80" },
        horizon: { name: "Horizon", bg: "#1c1e26", bgAlt: "#14151b", bgClear: "#001c1e26",
            text: "#d5d8da", text2: "#b0b3b6", muted: "#787b80", faint: "#5d5f65", line: "#404249",
            cell: "#272931", cellLo: "#24262e", cellHi: "#373940", surface: "#2e3037", field: "#121419",
            accent: "#e95678", sel: "#d5d8da", popup: "#f21c1e26", toastBg: "#f014151b", warn: "#ff8a80" },
        moonlight: { name: "Moonlight", bg: "#222436", bgAlt: "#181926", bgClear: "#00222436",
            text: "#c8d3f5", text2: "#a7b0cf", muted: "#757c96", faint: "#5c6179", line: "#454756",
            cell: "#2d2f40", cellLo: "#2a2c3d", cellHi: "#3d3e4e", surface: "#343646", field: "#161723",
            accent: "#82aaff", sel: "#c8d3f5", popup: "#f2222436", toastBg: "#f0181926", warn: "#ff8a80" },
        poimandres: { name: "Poimandres", bg: "#1b1e28", bgAlt: "#13151c", bgClear: "#001b1e28",
            text: "#a6accd", text2: "#8a90ac", muted: "#60657a", faint: "#4c5062", line: "#3f424a",
            cell: "#262933", cellLo: "#232630", cellHi: "#363942", surface: "#2d3039", field: "#12141a",
            accent: "#5de4c7", sel: "#a6accd", popup: "#f21b1e28", toastBg: "#f013151c", warn: "#ff8a80" },
        vesper: { name: "Vesper", bg: "#101010", bgAlt: "#0b0b0b", bgClear: "#00101010",
            text: "#ffffff", text2: "#cfcfcf", muted: "#888888", faint: "#646464", line: "#363636",
            cell: "#1c1c1c", cellLo: "#181818", cellHi: "#2d2d2d", surface: "#232323", field: "#0a0a0a",
            accent: "#ffc799", sel: "#ffffff", popup: "#f2101010", toastBg: "#f00b0b0b", warn: "#ff8a80" },
        carbon: { name: "Carbon", bg: "#161616", bgAlt: "#0f0f0f", bgClear: "#00161616",
            text: "#f2f4f8", text2: "#c6c8cb", muted: "#848587", faint: "#636465", line: "#3b3b3b",
            cell: "#222222", cellLo: "#1e1e1e", cellHi: "#323232", surface: "#292929", field: "#0e0e0e",
            accent: "#78a9ff", sel: "#f2f4f8", popup: "#f2161616", toastBg: "#f00f0f0f", warn: "#ff8a80" },
        sunset: { name: "Sunset", bg: "#1f1520", bgAlt: "#160f16", bgClear: "#001f1520",
            text: "#f6e7ee", text2: "#cbbdc5", muted: "#8a7e87", faint: "#6a5e68", line: "#433a44",
            cell: "#2a212b", cellLo: "#271d28", cellHi: "#3a313b", surface: "#312832", field: "#140e15",
            accent: "#ff7e5f", sel: "#f6e7ee", popup: "#f21f1520", toastBg: "#f0160f16", warn: "#ff8a80" },
        lava: { name: "Lava", bg: "#1a0f0a", bgAlt: "#120a07", bgClear: "#001a0f0a",
            text: "#f5e6df", text2: "#c9bbb4", muted: "#887a74", faint: "#675a55", line: "#3f3531",
            cell: "#251b16", cellLo: "#221713", cellHi: "#352c27", surface: "#2c221e", field: "#110a06",
            accent: "#ff4500", sel: "#f5e6df", popup: "#f21a0f0a", toastBg: "#f0120a07", warn: "#ff8a80" },
        neon: { name: "Neon", bg: "#0a0a14", bgAlt: "#07070e", bgClear: "#000a0a14",
            text: "#e8fff9", text2: "#bccecb", muted: "#798486", faint: "#586064", line: "#31313a",
            cell: "#161620", cellLo: "#13131c", cellHi: "#272730", surface: "#1e1e27", field: "#06060d",
            accent: "#00ffd0", sel: "#e8fff9", popup: "#f20a0a14", toastBg: "#f007070e", warn: "#ff8a80" },
        matrix: { name: "Matrix", bg: "#020b05", bgAlt: "#010804", bgClear: "#00020b05",
            text: "#c9ffd6", text2: "#a1ceac", muted: "#66856e", faint: "#48604e", line: "#2a322d",
            cell: "#0f1712", cellLo: "#0b140e", cellHi: "#202823", surface: "#161f19", field: "#010703",
            accent: "#00ff41", sel: "#c9ffd6", popup: "#f2020b05", toastBg: "#f0010804", warn: "#ff8a80" },
        cyber: { name: "Cyberpunk", bg: "#120b1f", bgAlt: "#0d0816", bgClear: "#00120b1f",
            text: "#ede6ff", text2: "#c1bad2", muted: "#80788f", faint: "#5f586d", line: "#383243",
            cell: "#1e172a", cellLo: "#1a1427", cellHi: "#2e283a", surface: "#251f31", field: "#0c0714",
            accent: "#f9f002", sel: "#ede6ff", popup: "#f2120b1f", toastBg: "#f00d0816", warn: "#ff8a80" },
        bubblegum: { name: "Bubblegum", bg: "#1f1a24", bgAlt: "#161219", bgClear: "#001f1a24",
            text: "#fbeaf6", text2: "#cfc0cc", muted: "#8d828d", faint: "#6c636e", line: "#433f47",
            cell: "#2a252f", cellLo: "#27222c", cellHi: "#3a353e", surface: "#312c36", field: "#141117",
            accent: "#ff77c8", sel: "#fbeaf6", popup: "#f21f1a24", toastBg: "#f0161219", warn: "#ff8a80" },
        cocoa: { name: "Cocoa", bg: "#1c1410", bgAlt: "#140e0b", bgClear: "#001c1410",
            text: "#f2e6da", text2: "#c7bcb2", muted: "#877d75", faint: "#675e57", line: "#403a36",
            cell: "#27201c", cellLo: "#241c18", cellHi: "#37302d", surface: "#2e2723", field: "#120d0a",
            accent: "#d9a066", sel: "#f2e6da", popup: "#f21c1410", toastBg: "#f0140e0b", warn: "#ff8a80" },
        tealdeep: { name: "Deep Teal", bg: "#0a1f20", bgAlt: "#071616", bgClear: "#000a1f20",
            text: "#e0f4f4", text2: "#b5c9ca", muted: "#758a8a", faint: "#556a6a", line: "#314344",
            cell: "#162a2b", cellLo: "#132728", cellHi: "#273a3b", surface: "#1e3132", field: "#061415",
            accent: "#3ddbd9", sel: "#e0f4f4", popup: "#f20a1f20", toastBg: "#f0071616", warn: "#ff8a80" },
        jade: { name: "Jade", bg: "#0c1a14", bgAlt: "#08120e", bgClear: "#000c1a14",
            text: "#e0f5ec", text2: "#b6c9c1", muted: "#768880", faint: "#566760", line: "#333f3a",
            cell: "#182520", cellLo: "#15221c", cellHi: "#293530", surface: "#1f2c27", field: "#08110d",
            accent: "#00c896", sel: "#e0f5ec", popup: "#f20c1a14", toastBg: "#f008120e", warn: "#ff8a80" },
        midgold: { name: "Midnight Gold", bg: "#0b0c14", bgAlt: "#08080e", bgClear: "#000b0c14",
            text: "#ecebf2", text2: "#bfbec6", muted: "#7c7c83", faint: "#5a5a62", line: "#32333a",
            cell: "#171820", cellLo: "#14151c", cellHi: "#282930", surface: "#1f1f27", field: "#07080d",
            accent: "#ffd166", sel: "#ecebf2", popup: "#f20b0c14", toastBg: "#f008080e", warn: "#ff8a80" },
        githublight: { name: "GitHub (light)", bg: "#ffffff", bgAlt: "#f5f5f5", bgClear: "#00ffffff",
            text: "#1f2328", text2: "#4c4f53", muted: "#8f9194", faint: "#b1b2b4", line: "#d9d9d9",
            cell: "#f2f2f2", cellLo: "#f7f7f7", cellHi: "#e6e6e6", surface: "#eeeeee", field: "#ffffff",
            accent: "#0969da", sel: "#1f2328", popup: "#f2ffffff", toastBg: "#f0ffffff", warn: "#c62828" },
        gruvlight: { name: "Gruvbox (light)", bg: "#fbf1c7", bgAlt: "#f1e7bf", bgClear: "#00fbf1c7",
            text: "#3c3836", text2: "#625d53", muted: "#9c947e", faint: "#b8b094", line: "#d5cda9",
            cell: "#eee5bd", cellLo: "#f3eac1", cellHi: "#e2d9b3", surface: "#ebe1ba", field: "#fefbee",
            accent: "#af3a03", sel: "#3c3836", popup: "#f2fdf9e9", toastBg: "#f0fdf9e9", warn: "#c62828" },
        ayulight: { name: "Ayu (light)", bg: "#fafafa", bgAlt: "#f0f0f0", bgClear: "#00fafafa",
            text: "#5c6166", text2: "#7c8084", muted: "#abaeb0", faint: "#c3c4c6", line: "#d4d4d4",
            cell: "#eeeeee", cellLo: "#f2f2f2", cellHi: "#e1e1e1", surface: "#eaeaea", field: "#fefefe",
            accent: "#ff9940", sel: "#5c6166", popup: "#f2fdfdfd", toastBg: "#f0fdfdfd", warn: "#c62828" },
        dawnrose: { name: "Rosé Pine Dawn", bg: "#faf4ed", bgAlt: "#f0eae4", bgClear: "#00faf4ed",
            text: "#575279", text2: "#787290", muted: "#a8a3b3", faint: "#c1bbc4", line: "#d4cfc9",
            cell: "#eee8e1", cellLo: "#f2ede6", cellHi: "#e1dcd5", surface: "#eae4de", field: "#fefcfa",
            accent: "#d7827e", sel: "#575279", popup: "#f2fdfbf8", toastBg: "#f0fdfbf8", warn: "#c62828" },
        mintlight: { name: "Mint", bg: "#eef7f2", bgAlt: "#e4ede8", bgClear: "#00eef7f2",
            text: "#1c2b24", text2: "#46544d", muted: "#85918b", faint: "#a4b0aa", line: "#cad2ce",
            cell: "#e2ebe6", cellLo: "#e7f0eb", cellHi: "#d6deda", surface: "#dfe7e2", field: "#fafdfb",
            accent: "#1b8a5a", sel: "#1c2b24", popup: "#f2f8fcfa", toastBg: "#f0f8fcfa", warn: "#c62828" },
        lavender: { name: "Lavender", bg: "#f1eefa", bgAlt: "#e7e4f0", bgClear: "#00f1eefa",
            text: "#2a2540", text2: "#524d65", muted: "#8e8a9d", faint: "#aba8b9", line: "#cdcad4",
            cell: "#e5e2ee", cellLo: "#eae7f2", cellHi: "#d9d6e1", surface: "#e1dfea", field: "#fbfafe",
            accent: "#6b4fd3", sel: "#2a2540", popup: "#f2f9f8fd", toastBg: "#f0f9f8fd", warn: "#c62828" },
        // newer themes: just the four colours (exact), the rest worked out the way a custom theme's is
        cinema: { name: "Cinema", exact: true, bg: "#1a0a0c", text: "#f3e6d3", accent: "#d4a437", surface: "#2e1417" },
        royal: { name: "Royal", exact: true, bg: "#120b24", text: "#ece6f7", accent: "#e0b84c", surface: "#25183f" },
        coral: { name: "Coral Reef", exact: true, bg: "#0a1d22", text: "#e6f4f2", accent: "#ff7a66", surface: "#14343a" },
        toxic: { name: "Toxic", exact: true, bg: "#0b0d08", text: "#eaf0dc", accent: "#c6ff1a", surface: "#1d2214" },
        steel: { name: "Steel", exact: true, bg: "#1b2128", text: "#e3e8ee", accent: "#9fb4c7", surface: "#2a333d" },
        mars: { name: "Mars", exact: true, bg: "#1c0f0a", text: "#f3e3da", accent: "#e8602c", surface: "#321c13" },
        mono: { name: "Mono", exact: true, bg: "#101010", text: "#f0f0f0", accent: "#ffffff", surface: "#232323" },
        blueprint: { name: "Blueprint", exact: true, bg: "#0c2a5a", text: "#eaf3ff", accent: "#7fd0ff", surface: "#163a74" },
        arctic: { name: "Arctic", exact: true, bg: "#eaf3f8", text: "#10242e", accent: "#1b8fb8", surface: "#d6e6ef" },
        sakura: { name: "Sakura", exact: true, bg: "#fbeef1", text: "#3a1e28", accent: "#d6457a", surface: "#f3d9e1" },
        sepia: { name: "Sepia", exact: true, bg: "#efe3cc", text: "#3b2a18", accent: "#a8571b", surface: "#e2d1b2" },
        lagoon: { name: "Lagoon", exact: true, bg: "#e3f6f3", text: "#0f2e2b", accent: "#0f9d8a", surface: "#cdebe6" },
        sunrise: { name: "Sunrise", exact: true, bg: "#fff1dc", text: "#3a2210", accent: "#e5731a", surface: "#f6dfbb" }
    })
    // The theme's colours, with the accent colour chosen in Settings laid over.
    // Every theme is run through refine(): the same recipe for all of them
    // makes the colours stronger (deeper background, brighter text, a more
    // vivid highlight) and every surface a clear step from the background.
    // A custom theme is exact: the three colours chosen, the rest worked out.
    function mixc(a, b, t) {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1)
    }
    function refine(t, exact) {
        var bg0 = Qt.color(t.bg), tx0 = Qt.color(t.text), ac0 = Qt.color(t.accent)
        var dark = bg0.hslLightness < 0.5
        var bg = (dark && !exact)
            ? Qt.hsla(Math.max(0, bg0.hslHue), bg0.hslSaturation, bg0.hslLightness * 0.72, 1)
            : bg0
        var tx = exact ? tx0
            : Qt.hsla(Math.max(0, tx0.hslHue), tx0.hslSaturation * 0.9, dark ? 0.95 : 0.1, 1)
        var ac = ac0
        if (!exact) {
            var l = ac0.hslLightness
            l = dark ? Math.min(Math.max(l, 0.58), 0.7) : Math.min(Math.max(l, 0.3), 0.45)
            ac = Qt.hsla(Math.max(0, ac0.hslHue), Math.max(ac0.hslSaturation, 0.62), l, 1)
        }
        var k = dark ? 1 : 0.65
        var su = (exact && t.surface) ? Qt.color(t.surface) : null
        var edge = dark ? Qt.rgba(0, 0, 0, 1) : Qt.rgba(1, 1, 1, 1)
        var bgAlt = dark ? mixc(bg, Qt.rgba(0, 0, 0, 1), 0.3) : mixc(bg, tx, 0.05)
        return { name: t.name, bg: bg, bgAlt: bgAlt, bgClear: Qt.rgba(bg.r, bg.g, bg.b, 0),
            text: tx, text2: mixc(bg, tx, 0.8), muted: mixc(bg, tx, 0.62), faint: mixc(bg, tx, 0.4),
            line: su ? mixc(su, tx, 0.2) : mixc(bg, tx, 0.24 * k),
            cell: su ? mixc(bg, su, 0.7) : mixc(bg, tx, 0.085 * k),
            cellLo: su ? mixc(bg, su, 0.5) : mixc(bg, tx, 0.06 * k),
            cellHi: su ? mixc(su, tx, 0.12) : mixc(bg, tx, 0.18 * k),
            surface: su ? su : mixc(bg, tx, 0.12 * k), field: mixc(bg, edge, 0.35),
            accent: ac, sel: tx, popup: Qt.rgba(bg.r, bg.g, bg.b, 0.95),
            toastBg: Qt.rgba(bgAlt.r, bgAlt.g, bgAlt.b, 0.94), warn: dark ? "#ff8a80" : "#c62828" }
    }
    // Settings > Appearance > Theme variant: the same theme darker, lighter, or in its light / dark version (worked out from the
    // theme's own tint and accent, so Rose stays rose).
    function shade(t, mode) {
        var bg0 = Qt.color(t.bg), tx0 = Qt.color(t.text), ac0 = Qt.color(t.accent)
        var dark = bg0.hslLightness < 0.5
        var h = (bg0.hslHue >= 0 && bg0.hslSaturation > 0.04) ? bg0.hslHue : Math.max(0, ac0.hslHue)
        var s = Math.min(0.5, Math.max(0.12, bg0.hslSaturation))
        var ah = Math.max(0, ac0.hslHue), as = Math.max(ac0.hslSaturation, 0.62), al = ac0.hslLightness
        var L = bg0.hslLightness
        if (mode === "darker")
            return refine({ name: t.name, bg: Qt.hsla(Math.max(0, bg0.hslHue), bg0.hslSaturation, dark ? L * 0.5 : L * 0.84, 1),
                            text: tx0, accent: ac0 }, true)
        if (mode === "lighter")
            return refine({ name: t.name, bg: Qt.hsla(Math.max(0, bg0.hslHue), bg0.hslSaturation,
                                                      dark ? Math.min(0.3, L * 1.8 + 0.05) : L + (1 - L) * 0.6, 1),
                            text: tx0, accent: ac0 }, true)
        if (mode === "day")
            return refine({ name: t.name, bg: Qt.hsla(h, s * 0.9, 0.945, 1), text: Qt.hsla(h, 0.3, 0.12, 1),
                            accent: Qt.hsla(ah, as, Math.min(Math.max(al, 0.3), 0.45), 1),
                            surface: Qt.hsla(h, s * 0.9, 0.88, 1) }, true)
        if (mode === "night")
            return refine({ name: t.name, bg: Qt.hsla(h, s * 0.8, 0.075, 1), text: Qt.hsla(h, 0.25, 0.94, 1),
                            accent: Qt.hsla(ah, as, Math.min(Math.max(al, 0.58), 0.7), 1),
                            surface: Qt.hsla(h, s * 0.8, 0.16, 1) }, true)
        return t
    }
    // The theme's colours, with the accent colour chosen in Settings laid over.
    readonly property var th: {
        var t
        if (backend.theme === "custom")
            t = refine({ name: "Custom", bg: backend.customBg, text: backend.customText,
                         accent: backend.customAccent, surface: backend.customSurface }, true)
        else {
            t = themes[backend.theme] || themes.rose
            if (backend.theme !== "contrast") t = refine(t, !!t.exact)
        }
        if (backend.themeShade !== "std" && backend.theme !== "custom" && backend.theme !== "contrast")
            t = shade(t, backend.themeShade)
        if (backend.accent === "theme") return t
        var o = {}
        for (var k in t) o[k] = t[k]
        o.accent = backend.accent
        return o
    }
    // Colours for what is drawn over the video (controls, menus, toasts): the
    // same whatever the theme, so a light theme never puts pale text on video.
    readonly property var hv: ({ text: "#f2f2f5", text2: "#d0d0d8", muted: "#a4a4b0",
                                 faint: "#80808c", bg: th.bg,
                                 toastBg: "#e6101012", popup: "#f2181a1f" })
    // ---- layouts (chosen in Settings, remembered) --------------------------
    readonly property var layoutNames: ["classic", "cinema", "list", "guide"]
    readonly property real previewFrac: backend.previewSize === "small" ? 0.24
        : backend.previewSize === "medium" ? 0.34
        : backend.previewSize === "large" ? 0.44
        : backend.previewSize === "huge" ? 0.55
        : (backend.layout === "cinema" ? 0.5 : 0.34)
    readonly property bool previewRight: backend.previewSide === "right"
    // No preview at all: the Guide layout, or the Guide item on the rail.
    readonly property bool guideOnly: guideFull || backend.layout === "guide"
    property string problemShown: ""
    readonly property color accent: th.accent
    // the window and taskbar icon: the theme's accent, or the colour chosen in Settings > Appearance > App icon colour
    readonly property string wantIcon: backend.appIconPick === "theme" ? String(th.accent) : backend.appIconPick
    onWantIconChanged: backend.setIconColor(wantIcon)
    Component.onCompleted: backend.setIconColor(wantIcon)
    readonly property real cr: backend.cornerScale
    readonly property bool motion: backend.motionOn
    // Settings > Appearance > Overlay transparency: how much of the player controls' and menus' background lets the picture through
    readonly property real veil: 1 - backend.uiTransparency / 100
    function fade(c) { var q = Qt.color(c); return Qt.rgba(q.r, q.g, q.b, q.a * veil) }
    readonly property string clockFmt: backend.clock12 ? "h:mm AP" : "HH:mm"
    readonly property bool listMode: backend.layout === "list"
    readonly property color cellSel: th.accent      // the chosen accent, not white
    readonly property int baseFs: Math.max(13, Math.round(height / 48))
    // Menu size (Settings > Layout): everything is drawn in units of fs, so
    // this one number makes the buttons, the text and the guide's rows larger
    // or smaller together.
    readonly property real menuScale: backend.menuSize === "xsmall" ? 0.66
                                      : backend.menuSize === "small" ? 0.82
                                      : (backend.menuSize === "large" ? 1.3 : 1.0)
    readonly property int fs: Math.max(11, Math.round(baseFs * menuScale))
    // How much of the padding round rows in Settings, Layout and Playlists to keep.
    readonly property real menuPad: backend.menuSize === "xsmall" ? 0.45
                                    : backend.menuSize === "small" ? 0.7 : 1.0
    // The guide's rows: the smaller sizes also trim the space round the text.
    // Movies and shows: the poster size, and how much of the screen the
    // details at the top take (0: none, the posters fill it).
    readonly property real posterScale: 0.92       // every poster size is this much of its old size
    readonly property real posterW: posterScale * (backend.posterSize === "xsmall" ? 5.4
        : backend.posterSize === "small" ? 6.8
        : backend.posterSize === "large" ? 10.6
        : backend.posterSize === "huge" ? 13.2 : 8.4)
    readonly property bool vodList: backend.vodView === "list"
    // List view: a row's height by poster size (its thumbnail follows).
    readonly property string listRowSize: backend.listRows
    readonly property real listRowH: listRowSize === "xsmall" ? 3.2
        : listRowSize === "small" ? 4.2
        : listRowSize === "large" ? 6.8
        : listRowSize === "huge" ? 8.4 : 5.4
    // List text, and how much of the width the list takes (the details pane has the rest).
    readonly property real listTextK: backend.listText === "small" ? 0.85
        : backend.listText === "large" ? 1.25 : backend.listText === "huge" ? 1.5 : 1.0
    readonly property real listFrac: backend.listWidth === "narrow" ? 0.34
        : backend.listWidth === "wide" ? 0.60 : backend.listWidth === "full" ? 1.0 : 0.44
    // The Details area's share of the height as the setting asks for it...
    readonly property real infoBase: 0.42
    // ...and as drawn. The poster grid always shows whole rows: the row count that fits best is
    // chosen and the Details area gives or takes the little that is left over, so no row is
    // ever cut off at the bottom, whatever the poster size.
    readonly property int vodCols: Math.max(1, Math.floor((vodTop.width - fs * 2.4) / (fs * posterW)))
    readonly property real vodCellH: (Math.floor((vodTop.width - fs * 2.4) / vodCols) - fs * 0.6) * 1.5 + fs * 3.0
    readonly property real vodChrome: catTitle.height + (backend.vodSortable ? fs * 2.2 : 0) + fs * 0.8
    // The list view shows whole rows too: what is left over after the last whole row moves the
    // title, the sort bar and the list down a little instead of cutting a row off at the bottom.
    readonly property real listShift: {
        if (!vodList) return 0
        var y0 = fs * 1.2 + catTitle.height + (backend.vodSortable ? fs * 3.2 : fs * 0.4)
        var avail = height - y0 - fs * 0.4
        var rowH = fs * listRowH
        return rowH > 0 ? Math.max(0, avail - Math.floor(avail / rowH) * rowH) : 0
    }
    readonly property real infoFrac: {
        if (infoBase <= 0 || vodList || vodTop.height <= 0) return infoBase
        var h = vodTop.height
        var rows = Math.max(1, Math.round((h - infoBase * h - vodChrome) / vodCellH))
        var f = (h - vodChrome - rows * vodCellH) / h
        if (f < 0.16 && rows > 1) { rows -= 1; f = (h - vodChrome - rows * vodCellH) / h }
        return Math.max(0.16, Math.min(0.62, f))
    }
    readonly property real rowH: fs * (backend.menuSize === "xsmall" ? 2.3
                                       : backend.menuSize === "small" ? 2.8 : 3.3)
    readonly property real chanW: epg.width * (listMode ? 0.3 : 0.27)
    readonly property real winSpan: 9000            // 2.5 hours on screen
    readonly property bool isTv: backend.section === "tv"
    readonly property int sectionIndex: backend.section === "tv" ? (guideFull ? 2 : 1)
                                       : backend.section === "movies" ? 3 : 4

    onLevelChanged: { if (level !== 1) subFocus = false; if (level !== 0) sortFocus = false }
    property int level: 1
    property int railIndex: 1       // 0 search 1 tv 2 guide 3 movies 4 shows 5 recordings 6 settings
    property real nowSec: Date.now() / 1000
    property real winStart: half(nowSec)
    property real cursor: nowSec    // the time the guide's selection is at
    property string note: ""
    property string previewUrlCur: ""
    property string previewName: ""
    property string previewError: ""
    property bool full: false       // embedded video taking the whole window
    property bool hudOn: false      // ... and its controls showing
    readonly property bool previewOk: pvLoader.status === Loader.Ready
    readonly property bool previewing: backend.embedded
        ? (backend.playing && (!backend.current.vod || backend.current.catchup === true))
        : (previewOk && previewUrlCur !== "")
    onIsTvChanged: if (!isTv) stopPreview()

    // With the channel list grouped, the icon rail and the groups stay in view
    // beside the guide instead of sliding away.
    readonly property bool keepMenus: backend.groupBy !== "off" && backend.groupScreen && sectionIndex === 0
    property real railW: level === 2 ? fs * 11.5 : (level === 1 || keepMenus ? fs * 3.4 : 0)
    property real groupsW: level === 0 && !keepMenus ? 0 : fs * 14
    readonly property real viewW: keepMenus ? width - contentX : width      // what the guide has beside them
    Behavior on railW { enabled: root.motion; NumberAnimation { id: railAnim; duration: 240; easing.type: Easing.OutQuad } }
    Behavior on groupsW { enabled: root.motion; NumberAnimation { id: groupsAnim; duration: 240; easing.type: Easing.OutQuad } }
    // While the menus slide, the guide is drawn once into a picture and the
    // picture is moved: far cheaper than redrawing hundreds of rows each frame.
    readonly property bool sliding: railAnim.running || groupsAnim.running
    readonly property real contentX: Math.min(railW, fs * 3.4) + groupsW
    // The preview stays where it is while the menus slide: its place is the
    // one it has with the icon rail and the groups open.
    readonly property real previewAbsX: fs * 3.4 + fs * 14 + fs * 1.5
    property int hudFocus: 3        // which control the remote is on (10: the seek bar)
    property int lastBtn: 2
    property bool guideFull: false  // the guide alone, no preview
    property bool booted: false     // the first channel list has arrived
    property bool settled: false    // ...and the menus and lists behind the splash have had time to build
    onBootedChanged: if (booted) settleTimer.restart()
    Timer { id: settleTimer; interval: 1600; onTriggered: root.settled = true }
    property int wantCat: -1        // the row to start on, kept for a few seconds (the list view resets itself to 0 once the rows are built)

    function half(t) { return Math.floor(t / 1800) * 1800 }
    function hhmm(t) { return Qt.formatTime(new Date(t * 1000), clockFmt) }
    function pad(n) { return (n < 10 ? "0" : "") + n }
    function blockAt(blocks, t) {
        if (!blocks) return -1
        for (var i = 0; i < blocks.length; ++i)
            if (blocks[i].bs <= t && t < blocks[i].stop) return i
        return -1
    }
    property int guideDay: 0        // -7 .. 6: a week back (catch-up), today, a week ahead
    // how many days back the selected channel can go, asked fresh each time
    function minDayNow() { return -backend.archiveDays(epg.currentIndex) }
    property bool dayFocus: false   // the remote is on the day selector
    property bool subFocus: false       // the remote is on a group's list of categories
    property int subIdx: 0
    property int catKeep: -1            // the selected row, kept while the list is redrawn with the same rows
    property bool catKeepOn: false
    property var subMem: ({})           // group code -> the category last chosen in it
    onSubIdxChanged: {
        var r = backend.categories[catList.currentIndex]
        if (r && r.header) subMem[r.code] = subIdx
    }
    property bool fromSub: false        // the guide was opened from a group's list
    function leaveGuide() {             // Left / Back out of the guide
        level = 1
        var row = backend.categories[catList.currentIndex]
        if (fromSub && row && row.header) subFocus = true       // straight back to where it was
    }
    function enterSub() {               // a category chosen from a group's list: show its guide
        var kid = groupView.kids[subIdx]
        var head = backend.categories[catList.currentIndex]
        if (!kid) return
        if (head) backend.rememberGroup(head.code)
        backend.loadCategory(kid.id)
        fromSub = true
        subFocus = false
        resetGuide()
        level = 0
    }
    property bool previewFocus: false   // the remote is on the preview: Enter opens it full screen
    readonly property bool previewReachable: isTv && !guideOnly
    function dayStart(n) {
        var d = new Date()
        d.setHours(0, 0, 0, 0)
        d.setDate(d.getDate() + n)
        return d.getTime() / 1000
    }
    // Show another day: today from now, a later day from the evening
    // (or from the start / end of it when the cursor walked in from a side).
    function setDay(n, from) {
        n = Math.max(minDayNow(), Math.min(6, n))
        guideDay = n
        backend.setGuideDay(n)
        if (n === 0) { cursor = nowSec; winStart = half(nowSec); alignedNow = false; return }
        cursor = from === "start" ? dayStart(n)
               : from === "end" ? dayStart(n + 1) - 1800
               : dayStart(n) + 19 * 3600
        winStart = half(cursor) - (from === "end" ? 5400 : 0)
        showCursor()
    }
    function dayName(n) {
        var d = new Date(dayStart(n) * 1000)
        return (n === 0 ? "Today" : n === 1 ? "Tomorrow" : n === -1 ? "Yesterday"
                : Qt.formatDate(d, "dddd"))
    }
    function resetGuide() {
        dayFocus = false
        if (guideDay !== 0) { guideDay = 0; backend.setGuideDay(0) }
        cursor = nowSec
        winStart = half(nowSec)
        alignedNow = false
    }
    // Opening the guide on now: the window starts where the programme on now started (to the half hour), so it is not drawn as
    // if it began later than it did.
    // Once, for the first row shown when the guide opens, and only for a programme that began within the hour: moving down the
    // rows must never pull the window back (a programme that began at 06:00 is not worth showing from 06:00 at 08:00).
    property bool alignedNow: false
    function alignNow(block) {
        if (alignedNow || guideDay !== 0 || !block || Math.abs(cursor - nowSec) > 60) return
        alignedNow = true
        var w = half(block.bs)
        if (w < winStart && nowSec - w <= 3600) winStart = w
    }
    function showCursor() {
        while (cursor >= winStart + winSpan - 900) winStart += 1800
        if (cursor < winStart) winStart = half(cursor)
    }
    function say(text) {
        note = text
        noteTimer.restart()
    }
    function openGroups() { level = 1 }
    readonly property var hudActs: ["live", "prev", "back", "pause", "fwd", "next", "rec", "tracks", "fav"]
    readonly property var menuKinds: ["video", "audio", "sub", "favs", "info", "ext"]
    readonly property var menuNames: ["Video", "Audio", "Subtitles", "Favourites", "Info", "Open in"]
    property bool menuOn: false
    property int menuTab: 1
    property int menuIdx: 0
    property var menuRows: []
    property var menuLive: []       // the Info tab's lines: they change every second, so they are a text binding, not a new list
    function loadMenu() {
        menuRows = backend.trackList(menuKinds[menuTab])
        menuLive = menuRows.map(function (r) { return r.label })
        var i = 0
        for (var n = 0; n < menuRows.length; ++n) if (menuRows[n].on) { i = n; break }
        menuIdx = i
    }
    function refreshRows() {
        var cur = menuRows.length > 0 && menuIdx < menuRows.length ? menuRows[menuIdx].id : -1
        var rows = backend.trackList(menuKinds[menuTab])
        if (JSON.stringify(rows) === JSON.stringify(menuRows)) return       // nothing changed: the list stays exactly as it is
        if (menuTab === 4 && rows.length === menuRows.length) {             // Info: the same lines with new numbers: change the text only,
            var same = true                                                 // never rebuild the list (that flashed it, and cost a stutter)
            for (var k = 0; k < rows.length; ++k) if (rows[k].id !== menuRows[k].id || rows[k].on !== menuRows[k].on) { same = false; break }
            if (same) { menuLive = rows.map(function (r) { return r.label }); return }
        }
        var y = trackMenu.menuList.contentY                                            // a new model sends a list back to its top
        menuRows = rows
        menuLive = rows.map(function (r) { return r.label })
        for (var n = 0; n < menuRows.length; ++n) if (menuRows[n].id === cur) { menuIdx = n; break }
        if (menuIdx >= menuRows.length) menuIdx = Math.max(0, menuRows.length - 1)
        Qt.callLater(function () {
            trackMenu.menuList.contentY = y
            trackMenu.menuList.positionViewAtIndex(menuIdx, ListView.Contain)         // and the chosen row is on screen
        })
    }
    function openMenu() {
        hudTimer.stop()
        menuOn = true
        loadMenu()
    }
    function closeMenu() {
        menuOn = false
        showHud()
    }
    property double backStamp: 0
    function menuKey(e) {
        var k = e.key
        e.accepted = true
        if (k === Qt.Key_Up) menuIdx = Math.max(0, menuIdx - 1)
        else if (k === Qt.Key_Down) menuIdx = Math.min(menuRows.length - 1, menuIdx + 1)
        else if (k === Qt.Key_Left) { menuTab = (menuTab + menuKinds.length - 1) % menuKinds.length; loadMenu() }
        else if (k === Qt.Key_Right) { menuTab = (menuTab + 1) % menuKinds.length; loadMenu() }
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) {
            if (menuIdx >= 0 && menuIdx < menuRows.length) {
                if (menuRows[menuIdx].id !== -1 || menuTab === 5)
                    backend.selectTrack(menuKinds[menuTab], menuRows[menuIdx].id)
                menuTimer.restart()      // mpv answers a moment later
            }
        }
        else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Menu) { backStamp = Date.now(); closeMenu() }
        else e.accepted = false
    }
    function showHud() {
        if (!hudOn) { hudFocus = 10; lastBtn = 3 }      // the seek bar is chosen when the controls come up; Down goes to play/pause
        hudOn = true
        hudTimer.restart()
    }
    function transport(act) {
        if (act === "live") {       // already at the live edge: nothing to do
            if (backend.current.catchup || backend.paused || backend.behind >= 8) backend.goLive()
            showHud(); return
        }
        if (act === "pause") backend.togglePause()
        else if (act === "back") backend.seekBy(-backend.skipButton)
        else if (act === "fwd") backend.seekBy(backend.skipButton)
        else if (act === "prev") { if (backend.current.vod) backend.seekBy(-60); else backend.zap(-1) }
        else if (act === "next") { if (backend.current.vod) backend.seekBy(60); else backend.zap(1) }
        else if (act === "fav") {
            if (backend.favLists().length > 1) { menuTab = 3; openMenu(); return }   // pick the list
            backend.toggleCurrentFavourite()
        }
        else if (act === "rec") backend.toggleRecord()
        else if (act === "tracks") { openMenu(); return }
        else if (act === "stop") { backend.stopPlayback(); full = false; hudOn = false; return }
        else if (act === "close") { full = false; hudOn = false; return }
        showHud()
    }
    // Keys while the video is full screen.
    function playerKey(e) {
        if (menuOn) { menuKey(e); return }
        var k = e.key
        e.accepted = true
        if (screenBusy && (k === Qt.Key_Escape || k === Qt.Key_Back)) return   // a stray key as the TV wakes
        if (k >= Qt.Key_0 && k <= Qt.Key_9) { backend.digit(String(k - Qt.Key_0)); showHud() }
        else if (k === Qt.Key_Up && hudOn) {        // up to the seek bar
            if (hudFocus !== 10) { lastBtn = hudFocus; hudFocus = 10 }
            showHud()
        }
        else if (k === Qt.Key_Down && hudOn) {      // back down to the buttons
            if (hudFocus === 10) hudFocus = lastBtn
            showHud()
        }
        else if (k === Qt.Key_Up || k === Qt.Key_Down) showHud()   // never changes the channel
        else if (k === Qt.Key_PageUp || k === Qt.Key_MediaPrevious || k === Qt.Key_ChannelUp) {
            if (backend.current.vod) showHud(); else transport("prev")
        }
        else if (k === Qt.Key_PageDown || k === Qt.Key_MediaNext || k === Qt.Key_ChannelDown) {
            if (backend.current.vod) showHud(); else transport("next")
        }
        else if (k === Qt.Key_MediaRewind) transport("back")
        else if (k === Qt.Key_MediaFastForward) transport("fwd")
        else if ((k === Qt.Key_Left || k === Qt.Key_Right) && (!hudOn || hudFocus === 10)) {
            // scrubbing: from the bar, or straight from the picture
            var dir = k === Qt.Key_Left ? -1 : 1
            if (e.isAutoRepeat) {           // held: one smooth glide, not a jump on every key repeat
                seekStamp = Date.now()
                if (!seekGlide.running || seekDir !== dir) { seekDir = dir; seekLast = seekStamp; seekGlide.start() }
            } else {                        // a tap: one step
                seekHeldAt = Date.now(); seekStamp = 0; seekGlide.stop()
                backend.seekBy(dir * backend.skipBar * ((e.modifiers & Qt.ShiftModifier) ? 6 : 1))
            }
            if (!hudOn) { hudOn = true; hudFocus = 10 }
            showHud()
        }
        else if (k === Qt.Key_Left || k === Qt.Key_Right) {
            if (hudOn) {        // the controls are up: move along them
                var lo = backend.current.vod && !backend.current.catchup ? 1 : 0
                // left to right as drawn: Stop, the transport, LIVE, then the right-hand buttons
                var order = lo === 1 ? [1, 2, 3, 4, 5, 7, 8] : [1, 2, 3, 4, 5, 0, 6, 7, 8]
                var pos = Math.max(0, order.indexOf(hudFocus))
                if (hudFocus === 11) { if (k === Qt.Key_Right) hudFocus = order[0] }      // Stop: the far left
                else if (k === Qt.Key_Left && pos === 0) hudFocus = 11
                else hudFocus = order[Math.max(0, Math.min(order.length - 1,
                                                pos + (k === Qt.Key_Left ? -1 : 1)))]
                showHud()
            } else transport(k === Qt.Key_Left ? "back" : "fwd")
        }
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) {
            if (backend.commitSeek()) showHud()         // a scrub waiting: go there now
            else if (hudOn && hudFocus === 10) transport("pause")
            else if (hudOn) transport(hudFocus === 11 ? "stop" : hudActs[hudFocus]); else showHud()
        }
        else if (k === Qt.Key_End) { backend.goLive(); showHud() }
        else if (k === Qt.Key_Space || k === Qt.Key_MediaTogglePlayPause
                 || k === Qt.Key_MediaPlay || k === Qt.Key_MediaPause) transport("pause")
        else if (k === Qt.Key_I || k === Qt.Key_Info) showHud()
        else if (k === Qt.Key_F || k === Qt.Key_Menu) { backend.toggleCurrentFavourite(); showHud() }
        else if (k === Qt.Key_L) backend.playLast()
        else if (k === Qt.Key_G) backend.goLive()
        else if (k === Qt.Key_R) { if (!(backend.current.vod && !backend.current.catchup)) backend.toggleRecord() }
        else if (k === Qt.Key_T || k === Qt.Key_S) openMenu()
        else if (k === Qt.Key_MediaStop) { backend.stopPlayback(); full = false }
        else if (k === Qt.Key_Escape || k === Qt.Key_Back) {
            // Back peels one layer: the controls first, then the video itself.
            // (Some remotes send Back twice, so one just after a menu or the
            // controls closed is ignored.)
            if (e.isAutoRepeat || Date.now() - backStamp < 350) return
            if (hudOn) { hudOn = false; backStamp = Date.now() }
            else if (backend.vodPlaying && !backend.current.catchup) { backend.stopPlayback(); full = false }   // a film ends
            else full = false                       // a channel, or a catch-up, carries on as the preview
        }
        else e.accepted = false
    }
    function stopPreview() {
        if (backend.embedded) {
            if (!full) backend.stopPlayback()
            previewName = ""
            return
        }
        if (previewOk) pvLoader.item.stop()
        previewUrlCur = ""
        previewName = ""
        previewError = ""
    }
    // Enter on a channel: the first time previews it in the window, the
    // second time (same channel) hands over to full-screen mpv. Without a
    // working preview it goes straight to full screen.
    function enterChannel(i) {
        if (guideOnly) {
            backend.playIndex(i)
            if (backend.embedded) { full = true; showHud() }
            return
        }
        if (backend.embedded) {
            if (backend.isCurrent(i)) { full = true; showHud() }
            else {
                previewName = epg.currentItem ? epg.currentItem.rowName : ""
                backend.playIndex(i)
            }
            return
        }
        var url = backend.previewUrl(i)
        if (!previewOk || url === "") { backend.playIndex(i); return }
        if (url === previewUrlCur) {
            pvLoader.item.stop()        // free the provider's connection first
            handoff.idx = i
            handoff.restart()
            return
        }
        previewError = ""
        previewUrlCur = url
        previewName = epg.currentItem ? epg.currentItem.rowName : ""
        pvLoader.item.play(url)
    }
    function itemCount() { return isTv ? epg.count : vgrid.count }

    function setGuideFull(on) {
        if (on && embeddedPlaying()) backend.stopPlayback()
        guideFull = on
    }
    function embeddedPlaying() { return backend.embedded && backend.playing && !full }
    property double exitStamp: 0
    // Back at the left-most menu, when the app may be closed with it.
    function backLeave() {
        if (backend.backExit === "once") { Qt.quit(); return true }
        var now = Date.now()
        if (now - exitStamp < 3000) { Qt.quit(); return true }
        exitStamp = now
        say("Press Back again to exit")
        return true
    }
    function activateRail() {
        switch (railIndex) {
        case 0: search.open(); break
        case 1: backend.setSection("tv"); setGuideFull(false); level = 1; break
        case 2: backend.setSection("tv"); setGuideFull(true); resetGuide(); level = 0; break
        case 3: setGuideFull(false); backend.setSection("movies"); level = 1; break
        case 4: setGuideFull(false); backend.setSection("shows"); level = 1; break
        case 5: library.get().open("recordings"); break
        case 6: settings.get().open(); break
        }
    }

    Connections {
        target: backend
        function onCategoriesChanged() {
            // After the list has been rebuilt from the new rows.
            Qt.callLater(function() {
                if (!root.booted) {             // only the first load after the app starts
                    root.wantCat = backend.initialCategory
                    wantTimer.restart()
                }
                catList.currentIndex = backend.initialCategory
                debounce.restart()
                var r = backend.categories[backend.initialCategory]
                if (r && r.header) root.booted = true       // a group has no channels to wait for
            })
        }
        function onRowsWillChange() { catKeep = catList.currentIndex; catKeepOn = true }
        function onRowsChanged() {
            if (!catKeepOn) return
            Qt.callLater(function() {
                catKeepOn = false
                if (catKeep >= 0 && catKeep < catList.count && catList.currentIndex !== catKeep) catList.currentIndex = catKeep
            })
        }
        function onPlaybackEnded() {
            root.full = false
            root.requestActivate()
            root.raise()
        }
        // A zap in mpv moves the selection here, so the guide is already on
        // the right channel when you come back.
        function onNowPlaying(index) {
            if (index >= 0 && root.isTv) {
                epg.currentIndex = index
                epg.positionViewAtIndex(index, ListView.Contain)
            }
        }
        function onToast(text) { root.say(text) }
        function onListMoved(index) {
            vgrid.currentIndex = index
            vgrid.positionViewAtIndex(index, GridView.Contain)
        }
        function onTracksChanged() { if (root.menuOn) menuTimer.restart() }
        function onStatusChanged() {
            if (backend.problem !== "") root.booted = true
            if (backend.problem !== "") { root.problemShown = backend.problem; problemTimer.restart() }
            else root.problemShown = ""
        }
        function onPlaybackStarted() {
            if (movieInfo.fromSearch && search.visible) {        // started from a film's page that was opened from the search: the search steps aside and is back afterwards
                movieInfo.fromSearch = false
                search.keepCur = search.cur; search.back = true; search.visible = false; root.level = 0
                nav.forceActiveFocus()
            }
            if (movieInfo.visible) movieInfo.close()      // started from the film's page (a trailer, or Play after the question): the video is the screen now
            if (!backend.current.vod) { episodes.comeBack = false; if (library.item) library.item.comeBack = false }       // a channel is not an episode: no list to go back to
            if (backend.embedded) {
                if (episodes.visible) {                  // the video is the screen now; the list comes back when it ends
                    episodes.backSeason = episodes.season
                    episodes.backGi = episodes.ep ? episodes.ep.gi : -1
                    episodes.comeBack = true
                    episodes.close()
                }
                if (backend.current.vod || backend.trailerOn) root.full = true
                if (root.full) root.showHud()
            } else root.stopPreview()
        }
        function onSetupNeeded(message) {
            root.booted = true
            if (playlists.item) playlists.item.visible = false
            setup.get().open(true, message)
        }
        function onSetupResult(ok, message) {
            if (ok) { if (playlists.item) playlists.item.visible = false; if (setup.item) setup.item.close() }
            else setup.get().fail(message)
        }
        function onEpisodesReady(title, list) { episodes.show(title, list) }
    }
    Connections {
        target: channelModel
        function onModelReset() {
            epg.currentIndex = 0
            root.resetGuide()
        }
    }
    Connections {
        target: itemModel
        function onModelReset() {
            vgrid.currentIndex = 0
            detailTimer.restart()
        }
    }

    Timer {
        id: debounce
        interval: 150
        onTriggered: {
            if (root.wantCat >= 0 && catList.currentIndex !== root.wantCat) {
                catList.currentIndex = root.wantCat      // restarts this timer
                return
            }
            var c = backend.categories[catList.currentIndex]
            if (c && !c.header) backend.loadCategory(c.id)
        }
    }
    Timer { id: wantTimer; interval: 4000; onTriggered: root.wantCat = -1 }
    Timer {
        id: handoff
        property int idx: 0
        interval: 350
        onTriggered: backend.playIndex(idx)
    }
    Timer {
        id: detailTimer
        interval: 200
        onTriggered: backend.loadDetail(vgrid.currentIndex)
    }
    Timer {
        interval: 20000
        running: true
        repeat: true
        onTriggered: {
            // a selection that has not been moved sideways stays on "now": otherwise it keeps pointing at the programme that was airing when
            // the guide opened, and moving down the rows highlights the one before the one on air
            var followNow = root.guideDay === 0 && Math.abs(root.cursor - root.nowSec) < 1
            root.nowSec = Date.now() / 1000
            if (followNow) { root.cursor = root.nowSec; root.showCursor() }
        }
    }
    // The screen changing its refresh rate goes black and the TV may send
    // stray keys as it wakes: whatever was full screen stays full screen.
    readonly property bool screenBusy: backend.screenSwitching
    property bool fullBeforeSwitch: false
    onScreenBusyChanged: {
        backend.uiLog("screen switching " + screenBusy + ", full " + full)
        if (screenBusy) fullBeforeSwitch = full
        else if (fullBeforeSwitch && !full && backend.playing) { full = true; showHud() }
    }
    property double fullAt: 0
    Shortcut { sequences: ["F9", Qt.Key_Yellow]; context: Qt.ApplicationShortcut; onActivated: backend.mark() }   // F9 or the remote's yellow button: marks the log, something looked wrong just now
    Timer { id: fullSwitch; interval: 340; onTriggered: backend.setFullScreen(root.full) }
    onFullChanged: {
        fullAt = Date.now()
        backend.uiLog("full -> " + full)
        // The refresh-rate switch blanks the screen for a moment, which would cut the grow into full screen short: it waits for it.
        if (full && root.motion && videoHost.tileShown && backend.playing) fullSwitch.restart()
        else { fullSwitch.stop(); backend.setFullScreen(full) }
        pointerIdle = false; if (full) pointerTimer.restart(); else pointerTimer.stop()
        videoHost.animate = true; animTimer.restart()
        if (!full && backend.embedded && backend.vodPlaying && !backend.current.catchup) backend.stopPlayback()   // a film never plays on behind the menus (a catch-up does: it carries on in the preview)
        previewFocus = false
        if (!full && library.item && library.item.comeBack) library.item.reopen()          // out of a recording: back to the list it started from
        if (!full && episodes.comeBack) episodes.reopen()        // out of an episode: back to the list it started from
        if (!full && search.back && !episodes.visible) search.resume()
    }
    Timer { interval: 25000; running: !root.booted; onTriggered: root.booted = true }
    Connections {
        target: backend
        function onLayoutChanged() {
            if (backend.layout !== "guide") return
            root.stopPreview()
            if (backend.embedded && backend.playing && !root.full) backend.stopPlayback()
        }
    }
    // A mouse pointer left on the picture goes after a second of stillness.
    property bool pointerIdle: false
    Timer { id: pointerTimer; interval: 1000; onTriggered: root.pointerIdle = true }
    MouseArea {
        anchors.fill: parent
        z: 10000
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        cursorShape: root.full && root.pointerIdle ? Qt.BlankCursor : Qt.ArrowCursor
        onPositionChanged: { root.pointerIdle = false; pointerTimer.restart() }
    }
    Timer { id: animTimer; interval: root.motion ? 380 : 260; onTriggered: videoHost.animate = false }
    Timer {
        id: problemTimer
        interval: 8000
        onTriggered: root.problemShown = ""
    }
    Timer {
        id: noteTimer
        interval: 4000
        onTriggered: root.note = ""
    }

    // ---- keys -------------------------------------------------------------
    Item {
        id: nav
        anchors.fill: parent
        focus: true

        Keys.onReleased: (e) => {                   // a real release (not an auto-repeat one) ends a held scrub
            if (!e.isAutoRepeat && (e.key === Qt.Key_Left || e.key === Qt.Key_Right)) root.seekStamp = 0
        }
        Keys.onPressed: (e) => {
            if (root.full) { root.playerKey(e); return }
            root.wantCat = -1                           // you are choosing now
            var k = e.key
            var up = k === Qt.Key_Up, down = k === Qt.Key_Down
            var left = k === Qt.Key_Left, right = k === Qt.Key_Right
            var ok = k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
            var back = k === Qt.Key_Escape || k === Qt.Key_Back
            e.accepted = true
            if (k === Qt.Key_F2) {
                playlists.get().open()
            } else if (root.subFocus) {                 // a group's categories, one list
                var n = groupView.kids.length
                if (up) root.subIdx = root.subIdx <= 0 ? n - 1 : root.subIdx - 1
                else if (down) root.subIdx = root.subIdx >= n - 1 ? 0 : root.subIdx + 1
                else if (k === Qt.Key_PageUp) root.subIdx = Math.max(0, root.subIdx - 8)
                else if (k === Qt.Key_PageDown) root.subIdx = Math.min(n - 1, root.subIdx + 8)
                else if (ok || right) root.enterSub()
                else if (left || back) root.subFocus = false
                else e.accepted = false
            } else if (root.previewFocus) {             // the preview itself, from any menu
                if (ok) {
                    root.previewFocus = false
                    if (backend.playing) { root.full = true; root.showHud() }       // open what is on
                    else if (epg.currentIndex >= 0) root.enterChannel(epg.currentIndex)  // nothing yet: play the chosen channel
                }
                else if (down || back) root.previewFocus = false
                else if (left) { root.previewFocus = false; root.level = 1 }          // back to the groups
                else if (right) {                                                    // round to the left-most menu
                    root.previewFocus = false
                    root.railIndex = root.sectionIndex
                    root.level = 2
                }
                else if (!up) e.accepted = false
            } else if (root.level === 2) {
                if (left && root.previewReachable) root.previewFocus = true
                else if (up) root.railIndex = root.railIndex <= 0 ? 6 : root.railIndex - 1
                else if (down) root.railIndex = root.railIndex >= 6 ? 0 : root.railIndex + 1
                else if (back && backend.playing && (backend.backPlay === "full" || backend.backExit === "off")) { root.full = true; root.showHud() }   // back to what is on
                else if (back && backend.backExit !== "off" && root.backLeave()) { }
                else if (right || back) root.level = 1
                else if (ok) root.activateRail()
                else e.accepted = false
            } else if (root.level === 1) {
                var row = backend.categories[catList.currentIndex]
                var step = k === Qt.Key_PageUp ? -8 : (k === Qt.Key_PageDown ? 8 : 0)
                if (up) catList.currentIndex = catList.currentIndex <= 0
                                               ? catList.count - 1 : catList.currentIndex - 1
                else if (down) catList.currentIndex = catList.currentIndex >= catList.count - 1
                                               ? 0 : catList.currentIndex + 1
                else if (step !== 0) catList.currentIndex = Math.max(0,
                    Math.min(catList.count - 1, catList.currentIndex + step))
                else if (k === Qt.Key_Home) catList.currentIndex = 0
                else if (k === Qt.Key_End) catList.currentIndex = catList.count - 1
                else if ((k === Qt.Key_F || k === Qt.Key_Menu) && row && row.header)
                    catList.currentIndex = backend.togglePin(catList.currentIndex)
                else if (left || back) { root.railIndex = root.sectionIndex; root.level = 2 }
                else if (row && row.header && (right || ok)) {
                    if (backend.groupScreen) {
                        if (groupView.kids.length > 0) root.subFocus = true      // keeps its place
                    } else if (right && row.open) catList.currentIndex = Math.min(catList.count - 1,
                                                                                  catList.currentIndex + 1)
                    else catList.currentIndex = backend.toggleGroup(catList.currentIndex)
                }
                else if (right || ok) {
                    if (root.itemCount() > 0) { root.previewFocus = false; root.resetGuide(); root.level = 0 }
                } else if (e.text.length === 1 && /[A-Za-z]/.test(e.text)) root.jumpTo(e.text)
                else e.accepted = false
            } else if (root.isTv) {
                root.tvKey(e, up, down, left, right, ok, back)
            } else {
                root.vodKey(e, up, down, left, right, ok, back)
            }
        }
    }

    // Type "uk" in the group list to land on United Kingdom (or the first
    // name that starts that way); a pause starts a new word.
    property string typed: ""
    Timer { id: typeTimer; interval: 1100; onTriggered: root.typed = "" }
    function jumpTo(ch) {
        typed += ch.toLowerCase()
        typeTimer.restart()
        var rows = backend.categories, i
        for (i = 0; i < rows.length; ++i)        // a country's own letters first
            if (rows[i].header && rows[i].code.toLowerCase() === typed) {
                catList.currentIndex = i; return
            }
        for (i = 0; i < rows.length; ++i)
            if (rows[i].name.toLowerCase().indexOf(typed) === 0) {
                catList.currentIndex = i; return
            }
        typed = ch.toLowerCase()                 // no match: start over from this letter
        for (i = 0; i < rows.length; ++i)
            if (rows[i].name.toLowerCase().indexOf(typed) === 0) {
                catList.currentIndex = i; return
            }
    }

    // A programme already shown (or, with *restart*, the one on now) on a
    // channel that keeps an archive: play it from its beginning.
    function catchupAt(i, restart) {
        var r = epg.currentItem
        if (!r || backend.archiveDays(i) <= 0) return false
        var bi = blockAt(r.rowBlocks, cursor)
        if (bi < 0) return false
        var b = r.rowBlocks[bi]
        if (b.gap) return false
        var airing = b.start <= nowSec && nowSec < b.stop
        if (!(b.stop <= nowSec || (restart && airing))) return false
        if (!restart && backend.catchupPlaying(i, b.start, b.stop)) {      // already playing: only fill the window
            if (backend.embedded) { full = true; showHud() }
            return true
        }
        backend.playCatchup(i, b.start, b.stop, b.title)
        if (backend.embedded) { full = true; showHud() }
        return true
    }

    function tvKey(e, up, down, left, right, ok, back) {
        var i = epg.currentIndex
        if (dayFocus) {                         // the day selector
            if (up && previewReachable) { dayFocus = false; previewFocus = true }
            else if (left) setDay(guideDay - 1)
            else if (right) setDay(guideDay + 1)
            else if (down || ok || back) dayFocus = false
            else if (e.key === Qt.Key_Home) setDay(0)
            else e.accepted = false
            return
        }
        if (e.key === Qt.Key_BracketLeft && !listMode) { setDay(guideDay - 1); return }
        if (e.key === Qt.Key_BracketRight && !listMode) { setDay(guideDay + 1); return }
        if (up && i <= 0 && !listMode) dayFocus = true
        else if (up && i <= 0 && previewReachable) previewFocus = true
        else if (up) epg.currentIndex = Math.max(0, i - 1)
        else if (down) epg.currentIndex = Math.min(epg.count - 1, i + 1)
        else if (e.key === Qt.Key_PageUp) epg.currentIndex = Math.max(0, i - 8)
        else if (e.key === Qt.Key_PageDown) epg.currentIndex = Math.min(epg.count - 1, i + 8)
        else if (listMode && (left || right)) {         // no timeline: Left goes to the groups
            if (left) leaveGuide()
            else e.accepted = false
        }
        else if (left || right) {
            if (i < 0) return
            var t = backend.stepCursor(i, cursor, left ? -1 : 1)
            if (left && t < 0) {
                if (guideDay > minDayNow()) setDay(guideDay - 1, "end")     // on to the day before
                else leaveGuide()
            }
            else if (right && t === cursor && guideDay < 6) setDay(guideDay + 1, "start")
            else if (t >= 0 && t !== cursor) { cursor = t; showCursor() }
        }
        else if (ok) { if (i >= 0 && !catchupAt(i, false)) enterChannel(i) }
        else if (e.key === Qt.Key_AudioRewind || e.key === Qt.Key_MediaPrevious
                 || e.key === Qt.Key_R) {           // from the start, if it has catch-up
            if (i >= 0 && !catchupAt(i, true)) say("No catch-up for this programme")
        }
        else if (e.key === Qt.Key_F) { if (i >= 0) backend.toggleFavourite(i) }
        else if (e.key === Qt.Key_Menu || e.key === Qt.Key_ContextMenu) { if (i >= 0) chanMenu.open(i, epg.currentItem ? epg.currentItem.rowName : "") }
        else if (e.key === Qt.Key_M) favourites.get().open()
        else if (e.key === Qt.Key_L) { stopPreview(); backend.playLast() }
        else if (e.key === Qt.Key_Guide || e.key === Qt.Key_E) setGuideFull(!guideFull)
        else if (back) leaveGuide()
        else e.accepted = false
    }

    property bool sortFocus: false
    // Holding Left/Right while playing: the bar glides at a speed that builds up the longer it is held
    property int seekDir: 0
    property real seekHeldAt: 0
    property real seekStamp: 0
    property real seekLast: 0
    Timer {
        id: seekGlide
        interval: backend.current.vod ? 33 : 120
        repeat: true
        onTriggered: {
            var now = Date.now()
            if (now - root.seekStamp > 700) { stop(); return }        // let go (or the repeats stopped)
            var speed = Math.min(3000, 120 + (now - root.seekHeldAt) / 1000 * 400)   // seconds per second held
            // the bar is the programme (or film), so a short one would race across: scale to its length (an hour is full speed)
            var sp = hud.span
            speed *= sp > 0 ? Math.max(0.15, Math.min(1, sp / 3600)) : 1
            backend.seekBy(root.seekDir * speed * (now - root.seekLast) / 1000)
            root.seekLast = now
        }
    }
    function vodKey(e, up, down, left, right, ok, back) {
        if (e.key === Qt.Key_I || e.key === Qt.Key_Info) {      // Info: the whole description of the chosen title, from anywhere
            if (vgrid.count > 0) detailsFull.open()
            return
        }
        if (sortFocus) {                       // the sort bar above the posters
            if (left) backend.setVodSortIndex(Math.max(0, backend.vodSortIndex - 1))
            else if (right) backend.setVodSortIndex(Math.min(backend.vodSortLabels.length - 1, backend.vodSortIndex + 1))
            else if (down || ok || back) sortFocus = false
            return
        }
        if (up) {
            if (backend.vodSortable && vgrid.currentIndex < vgrid.columns) sortFocus = true
            else vgrid.moveCurrentIndexUp()
        }
        else if (down) vgrid.moveCurrentIndexDown()
        else if (right) {                       // along the row only: Down is how you move to the next row
            if (vgrid.currentIndex % vgrid.columns < vgrid.columns - 1 && vgrid.currentIndex < vgrid.count - 1)
                vgrid.moveCurrentIndexRight()
        }
        else if (left) {
            if (vgrid.currentIndex % vgrid.columns === 0) level = 1
            else vgrid.moveCurrentIndexLeft()
        }
        else if (ok) {
            if (vgrid.currentIndex >= 0) {
                var opts = backend.continueOptions(vgrid.currentIndex)
                if (opts.length > 0 && !backend.movieInfoFor(vgrid.currentIndex)) {
                    resumeMenu.open(vgrid.currentIndex, backend.continueTitle(vgrid.currentIndex), opts)
                } else if (backend.movieInfoFor(vgrid.currentIndex)) movieInfo.open(vgrid.currentIndex)
                else backend.playItem(vgrid.currentIndex)
            }
        }
        else if (e.key === Qt.Key_Menu || e.key === Qt.Key_ContextMenu) {      // the menu button: what you can do with this title
            if (vgrid.currentIndex >= 0 && vgrid.currentItem)
                vodMenu.open(vgrid.currentIndex, vgrid.currentItem.itemName, [
                    {id: "fav", label: vgrid.currentItem.isFav ? "Remove from favourites" : "Add to favourites"},
                    {id: "info", label: "Full description"}])
        }
        else if (e.key === Qt.Key_F) {
            if (vgrid.currentIndex >= 0) backend.toggleVodFavourite(vgrid.currentIndex)
        }
        else if (e.key === Qt.Key_S) backend.cycleVodSort()
        else if (back) level = 1
        else e.accepted = false
    }

    // ---- the guide / posters (shifts right when the menus open) ----------
    Item {
        id: content
        layer.enabled: root.sliding
        layer.smooth: false
        visible: !root.full || videoHost.animate
        x: root.contentX
        // Movies and shows in list view fit in what the menus leave, so the
        // details pane is not pushed off the screen while they are open.
        width: (!root.isTv && root.vodList) ? Math.max(root.width - root.contentX, root.fs * 20)
                                            : root.width
        height: root.height

        // TV: preview, info and the guide ----------------------------------
        Item {
            anchors.fill: parent
            visible: root.isTv

            readonly property var curRow: epg.currentItem
            readonly property var selBlock: {
                var r = curRow
                if (!r) return null
                var i = root.blockAt(r.rowBlocks, root.cursor)
                return i >= 0 ? r.rowBlocks[i] : null
            }
            onSelBlockChanged: root.alignNow(selBlock)

            Rectangle {
                id: preview
                // On the right it stays at the window's edge while the menus
                // slide in over the left (the content moves by contentX).
                x: root.previewRight ? root.width - width - root.fs * 1.5 - root.contentX
                                     : root.fs * 1.5
                visible: !root.guideOnly
                y: root.fs
                width: root.viewW * root.previewFrac
                height: width * 9 / 16
                radius: root.cr * root.fs * 0.6
                color: backend.embedded && root.previewing ? "transparent" : "#000000"
                clip: true
                Loader {
                    id: pvLoader
                    anchors.fill: parent
                    source: backend.embedded ? "" : "Preview.qml"
                    onLoaded: item.failed.connect(
                        function (m) { root.previewError = m })
                }
                Rectangle {
                    anchors.fill: parent
                    z: 5
                    visible: root.previewFocus
                    color: "transparent"
                    radius: parent.radius
                    border.width: Math.max(3, root.fs * 0.2)
                    border.color: root.accent
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        root.previewFocus = false
                        if (backend.playing) { root.full = true; root.showHud() }
                        else if (epg.currentIndex >= 0) root.enterChannel(epg.currentIndex)
                    }
                }
                Image {
                    anchors.centerIn: parent
                    width: parent.width * 0.3
                    height: parent.height * 0.3
                    visible: !root.previewing || root.previewError !== ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    // Decoded at about the size it is shown (as on Android). A big PNG scaled down
                    // by the scene graph leaves a pale fringe where the logo is transparent.
                    sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio * 1.5),
                                        Math.ceil(height * Screen.devicePixelRatio * 1.5))
                    smooth: true
                    mipmap: false
                    source: parent.parent.curRow ? parent.parent.curRow.rowIcon : ""
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: root.fs * 1.8
                    color: "#99000000"
                    visible: root.previewError !== ""       // only a failure is said; how to open it full screen is not
                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: root.fs * 0.6
                        anchors.rightMargin: root.fs * 0.6
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 0.8
                        color: root.previewError !== "" ? root.th.warn : root.th.muted
                        text: "Preview failed: " + root.previewError
                    }
                }
            }

            Column {
                id: info
                visible: !root.guideOnly
                x: root.previewRight ? root.fs * 1.5
                                     : preview.x + preview.width + root.fs * 1.5
                y: root.fs
                width: Math.max(0, root.previewRight ? preview.x - x - root.fs * 1.5
                                                     : root.viewW - x - root.fs * 2)
                spacing: root.fs * 0.4
                readonly property var b: parent.selBlock
                readonly property bool live: !!b && !b.gap && b.start <= root.nowSec
                                             && root.nowSec < b.stop

                Text {
                    width: parent.width
                    text: info.b ? (info.b.gap ? "No information" : info.b.title)
                                 : (parent.curRow ? parent.curRow.rowName : "")
                    elide: Text.ElideRight
                    font.pixelSize: root.fs * 2
                    lineHeight: 0.85; lineHeightMode: Text.ProportionalHeight
                    font.bold: true
                    color: root.th.text
                }
                Row {
                    spacing: root.fs
                    visible: !!info.b && !info.b.gap
                    Text {
                        text: info.b ? root.hhmm(info.b.start) + " – " + root.hhmm(info.b.stop) : ""
                        font.pixelSize: root.fs * 1.2
                        lineHeight: 0.85; lineHeightMode: Text.ProportionalHeight
                        color: root.th.text2
                    }
                    Rectangle {
                        visible: info.live
                        anchors.verticalCenter: parent.verticalCenter
                        width: root.fs * 7
                        height: 5
                        radius: 2
                        color: root.th.line
                        Rectangle {
                            height: parent.height
                            radius: 2
                            color: root.th.text
                            width: info.live
                                   ? parent.width * Math.max(0, Math.min(1,
                                        (root.nowSec - info.b.start)
                                        / (info.b.stop - info.b.start)))
                                   : 0
                        }
                    }
                    Text {
                        visible: info.live
                        text: info.live ? Math.max(0, Math.round(
                                              (info.b.stop - root.nowSec) / 60)) + " min" : ""
                        font.pixelSize: root.fs * 1.2
                        lineHeight: 0.85; lineHeightMode: Text.ProportionalHeight
                        color: root.th.text2
                    }
                }
                Text {
                    width: parent.width
                    text: info.b && info.b.desc ? info.b.desc : ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    font.pixelSize: root.fs
                    lineHeight: 0.85; lineHeightMode: Text.ProportionalHeight
                    color: root.th.muted
                }
            }
            Text {
                x: root.previewRight ? preview.x - width - root.fs * 0.5
                                     : parent.width - width - root.fs
                y: root.fs
                visible: !!parent.curRow && parent.curRow.rowFav
                text: "★"
                font.pixelSize: root.fs * 1.6
                color: "#ffd24c"
            }


            // Grouped list, and a group (a country, a kind of content) is the
            // chosen row: its categories take the guide's place until one is entered.
            Rectangle {
                id: groupView
                readonly property var catRow: root.level >= 1 ? (backend.categories[catList.currentIndex] || null) : null
                readonly property var kids: (visible && catRow) ? backend.groupContents(catRow.code) : []
                readonly property var info: (visible && catRow) ? backend.groupInfo(catRow.code) : ({ text: "" })
                visible: backend.groupBy !== "off" && backend.groupScreen && root.isTv && !!catRow && !!catRow.header
                x: 0
                y: 0
                width: root.width - root.contentX
                height: root.height
                color: root.th.bg
                z: 6
                readonly property real pad: root.fs * 1.5
                readonly property real listW: Math.min(root.fs * 30, (width - pad * 2) * 0.46)
                function showChosen() { gvList.positionViewAtIndex(root.subIdx, ListView.Contain) }
                onVisibleChanged: if (visible) { logoTimer.restart(); Qt.callLater(showChosen) }
                Connections { target: root; function onSubFocusChanged() { groupView.showChosen() } }
                onKidsChanged: { logoTimer.restart(); Qt.callLater(showChosen) }
                Connections { target: root; function onSubIdxChanged() { logoTimer.restart() } }
                Timer {
                    id: logoTimer
                    interval: 250
                    onTriggered: {
                        var k = groupView.kids[root.subIdx]
                        if (groupView.visible && k) backend.requestLogos(k.id)
                    }
                }
                Text {
                    id: gvTitle
                    x: groupView.pad
                    y: root.fs
                    text: groupView.catRow ? groupView.catRow.name : ""
                    font.pixelSize: root.fs * 1.9
                    font.bold: true
                    color: root.accent
                }
                ListView {
                    id: gvList
                    x: groupView.pad
                    y: gvTitle.y + gvTitle.height + root.fs * 0.8
                    width: groupView.listW
                    height: groupView.height - y - root.fs
                    clip: true
                    interactive: false
                    highlightMoveDuration: 0
                    spacing: root.fs * 0.25 * root.menuPad
                    model: groupView.kids
                    currentIndex: root.subIdx
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                    delegate: Rectangle {
                        readonly property bool here: index === root.subIdx
                        readonly property bool focused: root.subFocus && here
                        width: gvList.width
                        height: root.fs * (1.0 + 1.4 * root.menuPad)
                        radius: root.cr * root.fs * 0.4
                        color: focused ? root.cellSel : (here ? root.th.cellHi : root.th.surface)
                        MarqueeText {
                            x: root.fs * 0.9
                            width: parent.width - x - root.fs * (modelData.count > 0 ? 4.5 : 0.8)
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            running: parent.here && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                            pixelSize: root.fs * 1.05
                            bold: parent.focused
                            color: parent.focused ? root.th.bg : root.th.text
                        }
                        Text {
                            visible: modelData.count > 0
                            anchors.right: parent.right
                            anchors.rightMargin: root.fs * 0.9
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.count
                            font.pixelSize: root.fs * 0.9
                            color: parent.focused ? root.th.bg : root.th.muted
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { root.subIdx = index; root.enterSub() }
                        }
                    }
                }
                // Beside the list: what the group is, and the logos of the channels in the chosen category.
                Item {
                    id: gvSide
                    x: groupView.pad + groupView.listW + root.fs * 2
                    y: gvList.y
                    width: groupView.width - x - groupView.pad
                    height: gvList.height
                    Text {
                        id: gvDesc
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: (groupView.catRow ? groupView.catRow.name + ": " : "") + groupView.info.text
                        font.pixelSize: root.fs * 1.15
                        color: root.th.text
                    }
                    Text {
                        id: gvPick
                        y: gvDesc.height + root.fs * 0.5
                        width: parent.width
                        elide: Text.ElideRight
                        text: groupView.kids[root.subIdx] ? groupView.kids[root.subIdx].name : ""
                        font.pixelSize: root.fs * 1.0
                        font.bold: true
                        color: root.accent
                    }
                    Text {
                        y: gvPick.y + gvPick.height + root.fs * 0.15
                        width: parent.width
                        text: "Right or Enter opens it   \u2022   Left goes back"
                        font.pixelSize: root.fs * 0.85
                        color: root.th.muted
                    }
                    Item {
                        id: logoArea
                        y: gvPick.y + gvPick.height + root.fs * 2
                        width: parent.width
                        height: parent.height - y
                        clip: true
                        readonly property int n: backend.groupLogos.length
                        // Every logo is shown: the tiles shrink until they all fit.
                        readonly property real fit: {
                            for (var s = 1.0; s >= 0.3; s -= 0.04) {
                                var g = root.fs * 0.5 * Math.max(s, 0.5)
                                var c = Math.max(1, Math.floor((width + g) / (root.fs * 6.2 * s + g)))
                                var r = Math.floor((height + g) / (root.fs * 3.8 * s + g))
                                if (c * r >= n) return s
                            }
                            return 0.3
                        }
                        readonly property real tw: root.fs * 6.2 * fit
                        readonly property real th2: root.fs * 3.8 * fit
                        readonly property real gap: root.fs * 0.5 * Math.max(fit, 0.5)
                        readonly property int cols: Math.max(1, Math.floor((width + gap) / (tw + gap)))
                        readonly property int rows: Math.max(0, Math.floor((height + gap) / (th2 + gap)))
                        Repeater {
                            model: backend.groupLogos.slice(0, logoArea.cols * logoArea.rows)
                            Rectangle {
                                x: (index % logoArea.cols) * (logoArea.tw + logoArea.gap)
                                y: Math.floor(index / logoArea.cols) * (logoArea.th2 + logoArea.gap)
                                width: logoArea.tw
                                height: logoArea.th2
                                radius: root.cr * root.fs * 0.4
                                color: root.th.surface
                                Image {
                                    anchors.fill: parent
                                    anchors.margins: Math.max(2, logoArea.th2 * 0.1)
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectFit
                                    sourceSize.height: 96
                                    source: modelData
                                }
                            }
                        }
                    }
                }
            }

            Text {
                x: epg.x + root.chanW + root.fs
                y: epg.y + root.fs * 2
                visible: epg.count === 0 && backend.loading
                text: "Loading channels…"
                font.pixelSize: root.fs * 1.3
                color: root.th.muted
            }

            // time axis
            Item {
                id: axis
                visible: !root.listMode
                x: root.fs * 1.5
                y: root.guideOnly ? root.fs * 1.2 : preview.y + preview.height + root.fs * 1.2
                width: root.viewW - root.fs * 3
                height: root.listMode ? 0 : root.fs * 1.8
                Behavior on y { enabled: root.motion; NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                readonly property real pxs: (width - root.chanW) / root.winSpan
                Rectangle {                     // the day: Up from the first row picks another
                    width: root.chanW - root.fs * 0.6
                    height: parent.height - root.fs * 0.2
                    radius: height / 2
                    color: root.dayFocus ? root.accent : "transparent"
                    Text {
                        anchors.centerIn: parent
                        width: parent.width - root.fs * 0.6
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: root.dayFocus
                              ? "\u25C0  " + root.dayName(root.guideDay) + "  \u25B6"
                              : (root.guideDay === 0
                                 ? Qt.formatDateTime(new Date(root.nowSec * 1000), "ddd, d MMM, " + root.clockFmt)
                                 : root.dayName(root.guideDay) + Qt.formatDate(
                                       new Date(root.dayStart(root.guideDay) * 1000), ", d MMM"))
                        font.pixelSize: root.fs * 1.1
                        font.bold: true
                        color: root.dayFocus ? root.th.bg : root.accent
                    }
                }
                Repeater {
                    model: 5
                    Text {
                        x: root.chanW + index * 1800 * axis.pxs
                        text: root.hhmm(root.winStart + index * 1800)
                        font.pixelSize: root.fs * 1.05
                        color: root.th.text2
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: root.th.line
                }
            }

            ListView {
                id: epg
                x: root.fs * 1.5
                y: axis.y + axis.height + 2
                width: root.viewW - root.fs * 3
                height: root.height - y - root.fs * 0.4
                clip: true
                model: channelModel
                currentIndex: 0
                highlightMoveDuration: 0
                cacheBuffer: root.rowH * 4
                onCurrentIndexChanged: {
                    positionViewAtIndex(currentIndex, ListView.Contain)
                    // the window is only lined up with the programme on now for the row the guide opened on: once the selection has moved (the
                    // guide data can arrive after the first rows are on screen), moving down must never slide the time axis
                    root.alignedNow = true
                }
                onCountChanged: if (count > 0) root.booted = true

                delegate: Item {
                    id: erow
                    width: epg.width
                    height: root.listMode ? root.rowH * 1.45 : root.rowH
                    readonly property bool cur: ListView.isCurrentItem
                    property var rowBlocks: blocks
                    property string rowName: name
                    property string rowIcon: icon
                    property int rowNum: num
                    property bool rowFav: fav
                    readonly property bool archive: backend.archiveDays(index) > 0
                    MouseArea {                 // right button: the favourites menu
                        anchors.fill: parent
                        z: 5
                        acceptedButtons: Qt.RightButton
                        onClicked: { epg.currentIndex = index; chanMenu.open(index, erow.rowName) }
                    }
                    readonly property int selIdx: cur ? root.blockAt(rowBlocks, root.cursor) : -1
                    readonly property real pxs: progArea.width / root.winSpan

                    Rectangle {             // the chosen row: in the guide just the channel's end of it (the programme has its own highlight)
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        // in the guide it is as tall as a programme cell, with the same corners
                        readonly property real gapV: root.listMode ? 0 : Math.round(parent.height * 0.053)
                        width: root.listMode ? parent.width : root.chanW - gapV
                        anchors.topMargin: gapV
                        anchors.bottomMargin: root.listMode ? 1 : gapV
                        color: !erow.cur ? "transparent"
                               : (root.listMode && root.level === 0 && !root.previewFocus ? root.cellSel : root.th.cellLo)
                        radius: root.listMode ? root.cr * root.fs * 0.4 : root.cr * root.fs * 0.25
                    }
                    Item {
                        id: chanCol
                        width: root.chanW
                        height: parent.height
                        Text {
                            id: numT
                            x: root.fs * 0.2
                            width: root.fs * 2.4
                            anchors.verticalCenter: parent.verticalCenter
                            horizontalAlignment: Text.AlignRight
                            text: erow.rowNum > 0 ? erow.rowNum : index + 1
                            font.pixelSize: root.fs * 0.95
                            color: erow.cur ? (root.listMode && root.level === 0 && !root.previewFocus ? root.th.bg : root.accent)
                                            : root.th.muted
                        }
                        Image {
                            id: logo
                            x: numT.x + numT.width + root.fs * 0.6
                            width: root.fs * 3.2
                            height: parent.height * 0.72
                            anchors.verticalCenter: parent.verticalCenter
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            sourceSize: Qt.size(width * 2, height * 2)
                            source: erow.rowIcon
                        }
                        MarqueeText {           // the chosen channel's name scrolls if it is cut off
                            x: logo.x + logo.width + root.fs * 0.5
                            width: parent.width - x - root.fs * 1.6
                            anchors.verticalCenter: parent.verticalCenter
                            text: erow.rowName
                            running: erow.cur && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                            pixelSize: root.fs
                            bold: true
                            color: erow.cur ? (root.listMode && root.level === 0 && !root.previewFocus ? root.th.bg : root.accent)
                                            : root.th.text
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: root.fs * 0.4
                            anchors.verticalCenter: parent.verticalCenter
                            visible: erow.rowFav
                            text: "★"
                            font.pixelSize: root.fs
                            color: "#ffd24c"
                        }
                    }
                    Item {                      // Channel list layout: now, a progress bar, next
                        id: listArea
                        visible: root.listMode
                        x: root.chanW
                        width: parent.width - root.chanW
                        height: parent.height
                        readonly property bool sel: erow.cur && root.level === 0 && !root.previewFocus
                        readonly property int ni: root.blockAt(erow.rowBlocks, root.nowSec)
                        readonly property var nowB: ni >= 0 ? erow.rowBlocks[ni] : null
                        readonly property var nextB: ni >= 0 && ni + 1 < erow.rowBlocks.length
                                                     ? erow.rowBlocks[ni + 1] : null
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            x: root.fs * 0.4
                            width: parent.width - root.fs * 1.2
                            spacing: root.fs * 0.18
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: listArea.nowB && !listArea.nowB.gap ? listArea.nowB.title
                                                                          : "No information"
                                font.pixelSize: root.fs * 1.1
                                font.bold: true
                                color: listArea.sel ? root.th.bg : root.th.text
                            }
                            Rectangle {
                                visible: !!listArea.nowB && !listArea.nowB.gap
                                width: parent.width * 0.55
                                height: 4
                                radius: 2
                                color: listArea.sel ? Qt.rgba(0, 0, 0, 0.25) : root.th.line
                                Rectangle {
                                    height: parent.height
                                    radius: 2
                                    color: listArea.sel ? root.th.bg : root.accent
                                    width: listArea.nowB
                                           ? parent.width * Math.max(0, Math.min(1,
                                                 (root.nowSec - listArea.nowB.start)
                                                 / Math.max(1, listArea.nowB.stop - listArea.nowB.start)))
                                           : 0
                                }
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                visible: !!listArea.nextB && !listArea.nextB.gap
                                text: listArea.nextB ? "Next   " + root.hhmm(listArea.nextB.start)
                                                       + "   " + listArea.nextB.title : ""
                                font.pixelSize: root.fs * 0.85
                                color: listArea.sel ? root.th.bg : root.th.muted
                            }
                        }
                    }
                    Item {
                        id: progArea
                        visible: !root.listMode
                        x: root.chanW
                        width: parent.width - root.chanW
                        height: parent.height
                        clip: true
                        Repeater {
                            model: erow.rowBlocks
                            Rectangle {
                                readonly property real t0: Math.max(modelData.bs, root.winStart)
                                readonly property real t1: Math.min(modelData.stop,
                                                                    root.winStart + root.winSpan)
                                readonly property bool sel: erow.selIdx === index
                                                            && root.level === 0
                                visible: t1 > t0
                                // the gaps scale with the row (Android: 2 dp above and below, 3 dp between, on a screen of 2 px to the dp)
                                readonly property real gapV: Math.round(progArea.height * 0.053)
                                x: (t0 - root.winStart) * erow.pxs
                                y: gapV
                                height: progArea.height - gapV * 2
                                width: Math.max(0, (t1 - t0) * erow.pxs - Math.round(progArea.height * 0.079))
                                radius: root.cr * root.fs * 0.25
                                color: sel ? root.cellSel
                                           : (modelData.gap ? root.th.cell : root.th.cellHi)
                                Text {
                                    anchors.fill: parent
                                    anchors.leftMargin: root.fs * 0.7
                                    anchors.rightMargin: root.fs * 0.3
                                    verticalAlignment: Text.AlignVCenter
                                    text: modelData.title
                                    elide: Text.ElideRight
                                    font.pixelSize: root.fs * 0.9
                                    color: parent.sel ? root.th.bg : root.th.text
                                }
                            }
                        }
                    }
                }
            }

            // the "now" line
            Rectangle {
                readonly property real nx: epg.x + root.chanW
                                           + (root.nowSec - root.winStart) * axis.pxs
                visible: !root.listMode && root.nowSec >= root.winStart
                         && root.nowSec < root.winStart + root.winSpan
                x: nx
                y: axis.y + axis.height - root.fs * 0.3
                width: 2
                height: epg.height + root.fs * 0.3
                color: root.accent
            }
        }

        // Movies / Shows: details on top, poster rows below ----------------
        Item {
            id: vodTop
            anchors.fill: parent
            visible: !root.isTv
            readonly property var d: backend.detail || ({})
            readonly property string meta: [d.year, d.duration, d.genre]
                .filter(function (x) { return !!x }).join("   •   ")

            Backdrop {
                id: bd
                visible: root.infoFrac > 0 && !root.vodList
                // the picture's own proportions (16:9), tucked into the top right corner
                // two thirds of the width at the picture's own 16:9, not zoomed, from the top of the screen
                width: parent.width * 0.68
                height: width * 9 / 16
                x: parent.width - width
                y: 0
                fillMode: Image.PreserveAspectCrop
                verticalAlignment: Image.AlignTop       // faces, not the table
                shown: 0.6
                source: vodTop.d.backdrop ? vodTop.d.backdrop : ""
            }
            Rectangle {
                visible: root.infoFrac > 0 && !root.vodList
                x: bd.x
                y: bd.y
                width: bd.width * 0.7
                height: bd.height
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: root.th.bg }
                    GradientStop { position: 1.0; color: root.th.bgClear }
                }
            }
            Rectangle {                 // the bottom of the picture melts into the background
                visible: root.infoFrac > 0 && !root.vodList
                x: bd.x
                y: bd.y + bd.height * 0.45
                width: bd.width
                height: bd.y + bd.height - y
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.th.bgClear }
                    GradientStop { position: 1.0; color: root.th.bg }
                }
            }

            Column {
                id: detailsCol
                visible: root.infoFrac > 0 && !root.vodList
                x: root.fs * 1.5
                y: root.fs * 1.2
                width: parent.width * 0.62
                spacing: root.fs * 0.5
                Text {
                    width: parent.width
                    text: vodTop.d.title ? vodTop.d.title : ""
                    wrapMode: Text.Wrap
                    maximumLineCount: root.infoFrac >= 0.5 ? 2 : 1
                    elide: Text.ElideRight
                    font.pixelSize: root.fs * 2
                    font.bold: true
                    color: root.th.text
                }
                Row {
                    spacing: root.fs
                    Rectangle {
                        visible: !!vodTop.d.rating
                        width: rt.width + root.fs * 0.8
                        height: root.fs * 1.6
                        radius: root.cr * root.fs * 0.25
                        color: root.cellSel
                        Text {
                            id: rt
                            anchors.centerIn: parent
                            text: vodTop.d.rating
                                  ? vodTop.d.rating : ""
                            font.pixelSize: root.fs * 0.95
                            color: root.th.bg
                        }
                    }
                    Text {
                        text: vodTop.meta
                        font.pixelSize: root.fs * 1.05
                        color: root.th.text2
                    }
                }
                Text {
                    id: castText
                    width: vodTop.width * 0.40          // wraps well before the artwork
                    visible: !!vodTop.d.cast && root.infoFrac >= 0.25
                    text: "Cast:   " + (vodTop.d.cast ? vodTop.d.cast : "")
                    wrapMode: Text.Wrap
                    maximumLineCount: root.infoFrac >= 0.5 ? 2 : 1
                    elide: Text.ElideRight
                    font.pixelSize: root.fs * 1.15
                    color: root.th.text2
                }
                Text {
                    width: vodTop.width * 0.40          // wraps well before the artwork
                    visible: !!vodTop.d.director && root.infoFrac >= 0.4
                    text: "Director:   " + (vodTop.d.director ? vodTop.d.director : "")
                    elide: Text.ElideRight
                    font.pixelSize: root.fs * 1.15
                    color: root.th.text2
                }
                Text {
                    id: plotText
                    width: vodTop.width * 0.40          // wraps well before the artwork
                    visible: root.infoFrac >= 0.25
                    text: vodTop.d.plot ? vodTop.d.plot : ""
                    wrapMode: Text.Wrap
                    // never nearer than about an inch to the group's name below: fewer lines, cut off with "..."
                    maximumLineCount: Math.max(1, Math.min(root.infoFrac >= 0.5 ? 8 : (root.infoFrac >= 0.4 ? 6 : 4),
                        Math.floor((catTitle.y - root.fs * 4 - detailsCol.y - y) / (font.pixelSize * 1.4))))
                    elide: Text.ElideRight
                    font.pixelSize: root.fs * 1.15
                    color: root.th.muted
                }
            }

            // List view: the selected title's artwork and details on the right
            Item {
                id: listPane
                visible: root.vodList && root.listFrac < 1
                x: parent.width * (root.listFrac + 0.03)
                // below the sort bar, which can run under the pane's side of the screen
                y: sortBar.visible ? vgrid.y : catTitle.y + root.listShift
                width: parent.width * (0.97 - root.listFrac) - root.fs * 1.4
                height: parent.height - y - root.fs
                clip: true
                Backdrop {
                    id: lbd
                    width: parent.width
                    height: parent.height * 0.5
                    fillMode: Image.PreserveAspectCrop
                    verticalAlignment: Image.AlignTop
                    shown: 0.9
                    radius: root.cr * root.fs * 0.4
                    source: vodTop.d.backdrop ? vodTop.d.backdrop
                            : (vgrid.currentItem ? vgrid.currentItem.iconUrl : "")
                }
                Rectangle {
                    y: lbd.height - root.fs * 5
                    width: parent.width
                    height: root.fs * 5
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: root.th.bgClear }
                        GradientStop { position: 1.0; color: root.th.bg }
                    }
                }
                Column {
                    y: lbd.height + root.fs * 0.2
                    width: parent.width
                    spacing: root.fs * 0.5
                    Text {
                        width: parent.width
                        text: vodTop.d.title ? vodTop.d.title : ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 1.7
                        font.bold: true
                        color: root.th.text
                    }
                    Text {
                        width: parent.width
                        text: (vodTop.d.rating ? "★ " + vodTop.d.rating + "    " : "") + vodTop.meta
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 1.05
                        color: root.th.text2
                    }
                    Text {
                        width: parent.width
                        visible: !!vodTop.d.cast
                        text: "Cast:   " + (vodTop.d.cast ? vodTop.d.cast : "")
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 0.95
                        color: root.th.text2
                    }
                    Text {
                        width: parent.width
                        visible: !!vodTop.d.file
                        text: "File:   " + (vodTop.d.file ? vodTop.d.file : "")
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 0.9
                        color: root.accent
                    }
                    Text {
                        width: parent.width
                        text: vodTop.d.plot ? vodTop.d.plot : ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 6
                        elide: Text.ElideRight
                        font.pixelSize: root.fs * 0.95
                        color: root.th.muted
                    }
                }
            }

            Text {
                id: catTitle
                x: root.fs * 1.5
                y: (root.infoFrac > 0 && !root.vodList) ? parent.height * root.infoFrac : root.fs * 1.2
                width: (root.vodList ? vodTop.width * root.listFrac - (root.listFrac >= 1 ? root.fs * 3 : 0)
                                     : parent.width - root.fs * 3)
                       - (posCount.visible ? posCount.width + root.fs * 0.9 : 0)      // room kept for "14 of 212" so a long name never runs under it
                text: (backend.categories[catList.currentIndex]
                      ? backend.categories[catList.currentIndex].name : "")
                elide: Text.ElideRight
                font.pixelSize: root.vodList ? root.fs * 2 : root.fs * 1.2     // list view: as large as the poster view's first line
                font.bold: true
                color: root.th.text
            }
            Text {                              // where you are in the group: "14 of 212"
                id: posCount
                visible: !root.isTv && vgrid.count > 0
                x: catTitle.x + catTitle.contentWidth + root.fs * 0.9
                y: catTitle.y + catTitle.baselineOffset - baselineOffset
                text: (vgrid.currentIndex + 1) + " of " + vgrid.count
                font.pixelSize: catTitle.font.pixelSize * 0.85
                color: root.th.muted
            }
            Rectangle {                         // a slim scroll bar: more below when the thumb is short
                id: vbar
                // exactly the rows that are showing, from the top of the first to the bottom of the last
                readonly property int rows: Math.max(1, Math.floor(vgrid.height / vgrid.cellHeight + 0.02))
                readonly property real viewH: rows * vgrid.cellHeight
                readonly property real ratio: viewH / Math.max(1, vgrid.contentHeight)
                property bool awake: false
                visible: !root.isTv && vgrid.count > 0 && ratio < 0.999
                x: vgrid.x + vgrid.width + root.fs * 0.35     // just outside the posters, in the margin
                y: vgrid.y + (root.vodList ? 0 : root.fs * 0.3)
                width: root.fs * 0.25
                height: viewH - (root.vodList ? 0 : root.fs * 0.6)
                radius: width / 2
                color: root.th.line
                opacity: awake ? 1 : 0.45
                Behavior on opacity { enabled: root.motion; NumberAnimation { duration: 300 } }
                Connections {
                    target: vgrid
                    function onCurrentIndexChanged() { vbar.awake = true; vbarTimer.restart() }
                }
                Timer { id: vbarTimer; interval: 2500; onTriggered: vbar.awake = false }
                Rectangle {
                    width: parent.width
                    radius: width / 2
                    color: root.accent
                    height: Math.max(root.fs * 2, parent.height * vbar.ratio)
                    y: (parent.height - height) * Math.max(0, Math.min(1,
                          (vgrid.contentY - vgrid.originY) / Math.max(1, vgrid.contentHeight - vbar.viewH)))
                }
            }
            Row {                               // sort bar: Up from the top row, Left/Right to choose
                id: sortBar
                visible: backend.vodSortable
                x: root.fs * 1.5
                y: catTitle.y + catTitle.height + root.fs * 0.3 + root.listShift
                height: visible ? root.fs * 1.9 : 0
                spacing: root.fs * 0.5
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Sort"
                    color: root.th.muted
                    font.pixelSize: root.fs * 0.95
                }
                Repeater {
                    model: backend.vodSortLabels
                    Rectangle {
                        readonly property bool on: index === backend.vodSortIndex
                        height: sortBar.height
                        width: sortTxt.implicitWidth + root.fs * 1.4
                        radius: height / 2
                        color: on ? (root.sortFocus ? root.th.accent : root.th.surface) : "transparent"
                        border.width: (root.sortFocus && on) ? 0 : 1
                        border.color: on ? root.th.accent : root.th.muted
                        Text {
                            id: sortTxt
                            anchors.centerIn: parent
                            text: modelData
                            font.pixelSize: root.fs * 0.9
                            font.bold: parent.on
                            color: (root.sortFocus && parent.on) ? root.th.bg : root.th.text
                        }
                    }
                }
            }
            GridView {
                id: vgrid
                // Whole columns of the size asked for, widened to fill the row
                // exactly: no empty strip at the right.
                readonly property int columns: root.vodList ? 1
                    : Math.max(1, Math.floor(width / (root.fs * root.posterW)))
                x: root.fs * 1.2
                y: (sortBar.visible ? sortBar.y + sortBar.height : catTitle.y + catTitle.height + root.listShift)
                   + root.fs * (sortBar.visible && root.vodList ? 1.0 : 0.4)
                // the list's share of the area the menus leave (the same width the
                // details pane is placed from), so the two never overlap
                width: root.vodList ? vodTop.width * root.listFrac - (root.listFrac >= 1 ? root.fs * 2.4 : 0)
                                    : root.width - root.fs * 2.4
                height: root.height - y - root.fs * 0.4
                clip: true
                model: itemModel
                currentIndex: 0
                highlightMoveDuration: 0
                cellWidth: Math.floor(width / columns)
                // a card is a whole 2:3 poster (nothing cropped) with its title row under it
                cellHeight: root.vodList ? root.fs * root.listRowH : (cellWidth - root.fs * 0.6) * 1.5 + root.fs * 3.0
                cacheBuffer: cellHeight * 2
                // Moving between rows glides: the wanted position is worked out here and contentY eases
                // to it (a new press while it moves just changes where it is heading). Instant with
                // Animations off.
                property real wantY: 0
                Behavior on contentY {
                    enabled: root.motion && !vgrid.moving
                    NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
                }
                function glide() {
                    if (cellHeight <= 0 || count === 0) return
                    var row = Math.floor(currentIndex / columns)
                    var top = row * cellHeight
                    var bottom = top + cellHeight
                    var w = wantY
                    if (top < w) w = top
                    else if (bottom > w + height) w = bottom - height
                    wantY = Math.max(0, Math.min(w, Math.max(0, contentHeight - height)))
                    contentY = wantY + originY
                }
                onCurrentIndexChanged: {
                    if (currentIndex <= 0) wantY = 0
                    glide()
                    detailTimer.restart()
                }
                onCountChanged: if (currentIndex <= 0) wantY = 0
                onCellHeightChanged: { positionViewAtIndex(currentIndex, GridView.Contain); wantY = contentY - originY }

                delegate: Item {
                    id: pcell
                    width: vgrid.cellWidth
                    height: vgrid.cellHeight
                    readonly property bool cur: GridView.isCurrentItem && root.level === 0
                    readonly property string iconUrl: icon
                    readonly property bool isFav: fav
                    readonly property string itemName: name
                    readonly property bool imdbAsked: backend.imdbRev >= 0 && backend.imdbWant(index)   // asks for IMDb's rating (when that is on)
                    Text {                      // saved as a favourite
                        id: favStar
                        z: 5
                        visible: fav
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: root.fs * 0.45
                        text: "\u2605"
                        font.pixelSize: root.fs * 1.3
                        color: "#ffc83d"
                        style: Text.Outline
                        styleColor: "#000000"
                    }
                    Rectangle {                 // one row of the list view
                        visible: root.vodList
                        anchors.fill: parent
                        anchors.margins: root.fs * 0.15
                        radius: root.cr * root.fs * 0.4
                        color: pcell.cur ? root.th.cellHi : "transparent"
                        border.width: pcell.cur ? 3 : 0
                        border.color: root.cellSel
                        RoundImage {
                            id: thumb
                            x: root.fs * 0.4
                            anchors.verticalCenter: parent.verticalCenter
                            height: parent.height - root.fs * 0.6
                            width: height * 0.67
                            radius: root.cr * root.fs * 0.25
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            sourceSize: Qt.size(width * 1.5, height * 1.5)
                            source: root.vodList ? icon : ""
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            x: thumb.x + thumb.width + root.fs * 0.8
                            width: parent.width - x - root.fs * 0.5
                            spacing: root.fs * 0.15
                            MarqueeText {           // the chosen title scrolls to show all of its name
                                width: parent.width
                                text: name
                                running: pcell.cur && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                                pixelSize: root.fs * (root.listRowH < 4 ? 0.95 : 1.15) * root.listTextK
                                bold: pcell.cur
                                color: pcell.cur ? root.th.text : root.th.text2
                            }
                            MarqueeText {
                                width: parent.width
                                visible: root.listRowH >= 2.6 * root.listTextK + 1.2
                                text: (rating !== "" && sub.indexOf("\u2605") < 0
                                       ? "\u2605 " + rating + "   " : "") + sub
                                running: pcell.cur && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                                pixelSize: root.fs * 0.85 * root.listTextK
                                color: root.th.muted
                            }
                        }
                    }
                    Rectangle {
                        visible: !root.vodList
                        anchors.fill: parent
                        anchors.margins: root.fs * 0.3
                        radius: root.cr * root.fs * 0.4
                        color: root.th.field
                        clip: true
                        RoundImage {
                            id: poster
                            width: parent.width
                            height: parent.height - root.fs * 2.4
                            radius: root.cr * root.fs * 0.4
                            topOnly: true
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            sourceSize: Qt.size(width * 1.5, height * 1.5)
                            source: root.vodList ? "" : icon
                        }
                        Rectangle {
                            visible: rating !== ""
                            x: root.fs * 0.4
                            y: poster.height - height - root.fs * 0.4
                            width: rtx.width + root.fs * 0.7
                            height: root.fs * 1.4
                            radius: root.cr * root.fs * 0.25
                            color: root.accent
                            Text {
                                id: rtx
                                anchors.centerIn: parent
                                text: rating
                                font.pixelSize: root.fs * 0.8
                                font.bold: true
                                color: root.th.bg
                            }
                        }
                        Rectangle {             // the chosen card's outline, over the picture so it always shows
                            anchors.fill: parent
                            z: 20
                            color: "transparent"
                            radius: parent.radius
                            border.width: pcell.cur ? 6 : 0
                            border.color: root.cellSel
                        }
                        MarqueeText {          // the chosen title scrolls to show all of its name
                            x: root.fs * 0.5
                            y: poster.height + root.fs * 0.35
                            width: parent.width - root.fs
                            text: name
                            running: pcell.cur && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                            pixelSize: root.fs * 0.85
                            bold: pcell.cur
                            color: pcell.cur ? root.th.text : root.th.text2
                        }
                    }
                }
            }
        }
    }

    // ---- groups ----------------------------------------------------------
    Item {
        id: groups
        visible: !root.full || videoHost.animate
        x: Math.min(root.railW, root.fs * 3.4)
        width: root.groupsW
        height: root.height
        clip: true

        ListView {
            id: catList
            x: root.fs * 0.5
            y: root.fs
            width: root.fs * 13.2
            height: root.height - root.fs * 2
            clip: true
            model: backend.categories
            currentIndex: 0
            highlightMoveDuration: 0
            onCurrentIndexChanged: {
                var gr = backend.categories[currentIndex]
                root.subIdx = (gr && gr.header && root.subMem[gr.code]) || 0     // each group keeps its place
                root.fromSub = false
                debounce.restart()
                positionViewAtIndex(currentIndex, ListView.Contain)
            }
            delegate: Rectangle {
                id: grow
                width: catList.width
                height: root.fs * 2.6
                radius: root.cr * root.fs * 0.4
                readonly property bool cur: ListView.isCurrentItem
                color: !cur ? "transparent" : (root.level === 1 && !root.previewFocus ? root.cellSel : root.th.surface)
                MarqueeText {                   // the chosen group's name scrolls if it is cut off
                    x: root.fs * (modelData.indent ? 1.9 : 1)
                    width: parent.width - x - root.fs * (modelData.header ? 2.6 : 0.5)
                    anchors.verticalCenter: parent.verticalCenter
                    text: (modelData.header ? (modelData.open ? "\u25be  " : "\u25b8  ") : "")
                          + (modelData.pinned ? "\u2605 " : "") + modelData.name
                    running: grow.cur && !root.full     // never while the picture fills the screen: it would keep redrawing under the video
                    pixelSize: root.fs * (modelData.indent ? 1.0 : 1.1)
                    bold: modelData.header
                    color: grow.cur && root.level === 1 && !root.previewFocus ? root.th.bg : root.th.text
                }
                Text {              // how many categories a country holds
                    visible: modelData.header
                    anchors.right: parent.right
                    anchors.rightMargin: root.fs * 0.6
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.count
                    font.pixelSize: root.fs * 0.85
                    color: grow.cur && root.level === 1 && !root.previewFocus ? root.th.bg : root.th.muted
                }
            }
        }
    }

    // ---- rail ------------------------------------------------------------
    Rectangle {
        id: rail
        visible: !root.full || videoHost.animate
        x: 0
        width: root.railW
        height: root.height
        color: root.th.bgAlt
        clip: true

        Column {
            x: root.fs * 0.5
            y: root.fs * 1
            width: root.fs * 9
            spacing: root.fs * 0.4
            RailItem { glyph: "search"; label: "Search"; index: 0 }
            RailItem { glyph: "tv"; label: "TV"; index: 1 }
            RailItem { glyph: "guide"; label: "Guide"; index: 2 }
            RailItem { glyph: "movie"; label: "Movies"; index: 3 }
            RailItem { glyph: "shows"; label: "Shows"; index: 4 }
            RailItem { glyph: "rec"; label: "Recordings"; index: 5 }
        }
        RailItem {
            x: root.fs * 0.5
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.fs * 1.5
            glyph: "gear"; label: "Settings"; index: 6
        }
    }

    component RailItem: Rectangle {
        id: ri
        property string glyph: ""
        property string label: ""
        property int index: 0
        readonly property bool picked: root.level === 2 ? root.railIndex === index
                                       : (index === root.sectionIndex && root.level >= 1)
        readonly property bool strong: root.level === 2 && !root.previewFocus
        width: Math.max(0, root.railW - root.fs)
        height: root.fs * 2.8
        radius: root.cr * root.fs * 0.4
        color: !picked ? "transparent" : (strong ? root.cellSel : root.th.line)
        Glyph {
            id: gl
            x: root.level === 2 ? root.fs * 0.9 : (ri.width - width) / 2
            anchors.verticalCenter: parent.verticalCenter
            width: root.fs * 1.5
            kind: ri.glyph
            col: ri.picked && ri.strong ? root.th.bg : root.th.text2
        }
        Text {
            x: root.fs * 3
            width: parent.width - root.fs * 3.4
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            visible: root.level === 2
            text: ri.label
            font.pixelSize: root.fs * 1.15
            color: ri.picked && ri.strong ? root.th.bg : root.th.text
        }
    }

    // ---- status line -------------------------------------------------------
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.fs * 2.6
        color: root.th.bgAlt
        z: 50
        visible: !root.full && (debugUi || root.note !== "" || root.problemShown !== "")
        Text {
            anchors.left: parent.left
            anchors.right: hint.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: root.fs
            text: root.note !== "" ? root.note
                  : (root.problemShown !== "" ? root.problemShown : backend.status)
            elide: Text.ElideRight
            font.pixelSize: root.fs * 0.95
            color: root.th.muted
        }
        Text {
            id: hint
            visible: debugUi
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: root.fs
            text: root.level === 0 ? (root.isTv ? "Enter preview, Enter again full screen   F favourite   L last"
                                                : "Enter play / open")
                                   : "Left / Right: move between menu, groups and guide"
            font.pixelSize: root.fs * 0.8
            color: root.th.faint
        }
    }

    // ---- search: channels, movies, shows and the guide, in sections --------
    // One centred column like Settings and Playlists. Down goes from the box
    // to the scope choices to the results; Up goes back; Left / Right on the
    // scope choices change what is searched.
    Rectangle {
        id: search
        property bool resuming: false           // coming back from a result: no fade, or the page under it shows through for a moment
        FadeIn { active: root.motion && !search.resuming }
        anchors.fill: parent
        visible: false
        color: root.th.bg
        z: 80
        readonly property var scopeIds: ["all", "channels", "movies", "shows", "epg"]
        readonly property var scopeNames: ["All", "Channels", "Movies", "Shows", "Guide"]
        property int scope: 0
        property int zone: 0                    // 0 the box, 1 the scopes, 2 the results
        property int cur: -1                    // the chosen result
        readonly property var rows: backend.searchRows
        readonly property real colW: Math.min(root.fs * 40, width * 0.88)
        readonly property real rowH: root.fs * (1.8 + 2.4 * root.menuPad)
        function open() {
            visible = true
            sinput.text = ""
            scope = 0
            cur = -1
            zone = 0
            backend.searchAll("", "all")
            backend.warmSearch()
            sinput.forceActiveFocus()
        }
        property bool back: false               // a result was opened: come back here
        property int keepCur: -1
        // Back with something typed clears the box (and keeps the search for next time); Back on an empty box closes.
        function backOut() {
            if (sinput.text.length > 0) {
                backend.addSearch(sinput.text)
                sinput.text = ""
                run()
                toBox()
            } else close()
        }
        function close() {
            visible = false
            back = false
            movieInfo.fromSearch = false
            nav.forceActiveFocus()
        }
        // Back from a result: the same search, the same place in it.
        function resume() {
            back = false
            resuming = true
            visible = true
            resuming = false
            run()
            cur = keepCur
            zone = cur >= 0 ? 2 : 0
            if (zone === 0) sinput.forceActiveFocus(); else search.forceActiveFocus()
        }
        function run() { searchDelay.stop(); backend.searchAll(sinput.text, scopeIds[scope]) }
        function toBox() { zone = 0; cur = -1; sinput.forceActiveFocus() }
        function next(d) {                      // the next result, skipping headers
            var i = cur
            while (true) {
                i += d
                if (i < 0) { zone = 1; cur = -1; search.forceActiveFocus(); return }
                if (i >= rows.length) return
                if (!rows[i].header) {
                    zone = 2; cur = i
                    results.positionViewAtIndex(i, ListView.Contain)
                    return
                }
            }
        }
        function choose() {
            var r = rows[cur]
            if (!r || r.header) return
            if (r.kind === "recent") {              // a previous search: type it again
                sinput.text = r.title
                run()
                toBox()
                return
            }
            if (r.kind === "clearrecent") {
                backend.clearSearches()
                cur = -1
                toBox()
                return
            }
            if (r.more) {                           // "Show all": that section on its own
                scope = scopeIds.indexOf(r.kind)
                cur = -1
                run()
                return
            }
            backend.addSearch(sinput.text)
            if (r.kind === "movies" && backend.openSearchMovie(r.index)) {      // the film's page over the search; Back comes back to the results
                movieInfo.fromSearch = true
                movieInfo.open(0)
                return
            }
            backend.openSearchResult(r.kind, r.index)
            if (r.kind === "shows") {               // stay here until the episodes are ready, so the
                keepCur = cur                       // channel list never flashes up in between
                back = true
                root.level = 0
                return
            }
            var keep = cur
            close()
            keepCur = keep
            back = true
            root.level = 0
            if (backend.embedded && (r.kind === "channels" || r.kind === "epg")) {
                root.full = true
                root.showHud()
            }
        }
        onRowsChanged: if (cur >= rows.length) cur = -1
        Keys.onPressed: (e) => {
            var k = e.key
            e.accepted = true
            if (zone === 1) {
                if (k === Qt.Key_Left) { scope = Math.max(0, scope - 1); run() }
                else if (k === Qt.Key_Right) { scope = Math.min(scopeIds.length - 1, scope + 1); run() }
                else if (k === Qt.Key_Up) toBox()
                else if (k === Qt.Key_Down) next(1)
                else if (k === Qt.Key_Escape || k === Qt.Key_Back) backOut()
                else e.accepted = false
                return
            }
            if (k === Qt.Key_Up) next(-1)
            else if (k === Qt.Key_Down) next(1)
            else if (k === Qt.Key_PageUp) { for (var a = 0; a < 6; ++a) next(-1) }
            else if (k === Qt.Key_PageDown) { for (var b = 0; b < 6; ++b) next(1) }
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) choose()
            else if (k === Qt.Key_Escape || k === Qt.Key_Back) backOut()
            else e.accepted = false
        }
        Timer { id: searchDelay; interval: backend.searchDelay; onTriggered: search.run() }
        MouseArea { anchors.fill: parent }

        Column {
            id: scol
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(root.fs, parent.height * 0.07)
            width: search.colW
            height: parent.height - y - root.fs
            spacing: root.fs * 0.4

            Text {
                text: "Search"
                font.pixelSize: root.fs * 1.9
                font.bold: true
                color: root.th.text
            }
            Rectangle {
                id: sbox
                width: parent.width
                height: root.fs * (1.2 + 1.6 * root.menuPad)
                radius: root.cr * root.fs * 0.5
                color: root.th.field
                border.width: search.zone === 0 ? 3 : 1
                border.color: search.zone === 0 ? root.accent : root.th.line
                TextInput {
                    id: sinput
                    anchors.fill: parent
                    anchors.leftMargin: root.fs * 1.2
                    anchors.rightMargin: root.fs * 1.2
                    verticalAlignment: TextInput.AlignVCenter
                    font.pixelSize: root.fs * 1.25
                    color: root.th.text
                    clip: true
                    onTextChanged: searchDelay.restart()
                    Keys.onPressed: (e) => {
                        var k = e.key
                        if (k === Qt.Key_Return || k === Qt.Key_Enter) {
                            search.run()
                            backend.addSearch(sinput.text)
                            e.accepted = true
                        } else if (k === Qt.Key_Down) {
                            search.zone = 1
                            search.forceActiveFocus()
                            e.accepted = true
                        } else if (k === Qt.Key_Escape || k === Qt.Key_Back) {
                            search.backOut()
                            e.accepted = true
                        }
                    }
                }
                Text {
                    visible: sinput.text === ""
                    anchors.verticalCenter: parent.verticalCenter
                    x: root.fs * 1.2
                    text: search.scope === 5 ? "A team or match, e.g. Newcastle v Chelsea"
                                           : "A channel, movie, show or programme"
                    font.pixelSize: root.fs * 1.1
                    color: root.th.faint
                }
            }
            Row {                                   // what to search
                spacing: root.fs * 0.5
                Repeater {
                    model: search.scopeNames
                    Rectangle {
                        readonly property bool picked: index === search.scope
                        readonly property bool here: picked && search.zone === 1
                        width: chipText.width + root.fs * 2
                        height: root.fs * 2.2
                        radius: height / 2
                        color: here ? root.accent : (picked ? root.th.surface : "transparent")
                        border.width: picked && !here ? 2 : 1
                        border.color: picked ? root.accent : root.th.line
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { search.scope = index; search.run() }
                        }
                        Text {
                            id: chipText
                            anchors.centerIn: parent
                            text: modelData
                            font.pixelSize: root.fs * 0.95
                            font.bold: parent.picked
                            color: parent.here ? root.th.bg : (parent.picked ? root.th.text : root.th.muted)
                        }
                    }
                }
            }
            Item { width: 1; height: root.fs * 0.1 }

            ListView {
                id: results
                width: parent.width
                height: scol.height - y
                clip: true
                interactive: false
                highlightMoveDuration: 0
                spacing: root.fs * 0.3 * root.menuPad
                model: search.rows
                delegate: Item {
                    readonly property bool hdr: modelData.header
                    readonly property bool here: index === search.cur
                    readonly property bool poster: modelData.kind === "movies" || modelData.kind === "shows"
                    width: results.width
                    height: hdr ? root.fs * 3.2 : (modelData.more ? search.rowH * 0.7 : search.rowH)
                    Item {                          // a section header: its own bar
                        visible: hdr
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: root.fs * 2
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: root.fs * 0.3
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.title
                            font.pixelSize: root.fs * 1.3
                            font.bold: true
                            color: root.accent
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: root.fs * 0.3
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.sub
                            font.pixelSize: root.fs * 0.9
                            color: root.th.muted
                        }
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: root.accent
                            opacity: 0.55
                        }
                    }
                    Rectangle {                     // "Show all N"
                        visible: !hdr && !!modelData.more
                        anchors.fill: parent
                        radius: root.cr * root.fs * 0.5
                        color: here ? root.accent : "transparent"
                        border.width: here ? 0 : 1
                        border.color: root.th.line
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { search.cur = index; search.zone = 2; search.choose() }
                        }
                        Text {
                            anchors.centerIn: parent
                            text: modelData.title + "   \u203A"
                            font.pixelSize: root.fs
                            font.bold: true
                            color: here ? root.th.bg : root.accent
                        }
                    }
                    Rectangle {
                        visible: !hdr && !modelData.more
                        anchors.fill: parent
                        radius: root.cr * root.fs * 0.5
                        color: here ? root.accent : root.th.surface
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { search.cur = index; search.zone = 2; search.choose() }
                        }
                        Rectangle {                 // the logo or poster
                            id: art
                            x: root.fs * 0.6
                            anchors.verticalCenter: parent.verticalCenter
                            height: parent.height - root.fs * 0.7
                            width: poster ? height * 0.68 : height * 1.3
                            radius: root.cr * root.fs * 0.25
                            color: here ? Qt.rgba(1, 1, 1, 0.22) : root.th.field
                            clip: true
                            Text {                  // until the picture arrives
                                anchors.centerIn: parent
                                visible: pic.status !== Image.Ready
                                text: modelData.title.replace(/^[0-9]+\s*/, "").charAt(0)
                                font.pixelSize: parent.height * 0.45
                                font.bold: true
                                color: here ? root.th.bg : root.th.faint
                            }
                            RoundImage {
                                id: pic
                                anchors.fill: parent
                                radius: poster ? art.radius : 0
                                anchors.margins: poster ? 0 : parent.height * 0.08
                                source: modelData.icon || ""
                                asynchronous: true
                                fadeIn: false           // the list is rebuilt on every letter typed: a fade each time looked like flashing
                                cache: true
                                fillMode: poster ? Image.PreserveAspectCrop : Image.PreserveAspectFit
                                sourceSize.height: 160
                            }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            x: art.x + art.width + root.fs * 0.9
                            width: parent.width - x - root.fs * 1.2
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: modelData.title
                                font.pixelSize: root.fs * 1.25
                                font.bold: true
                                color: here ? root.th.bg : root.th.text
                            }
                            Text {
                                visible: modelData.sub !== ""
                                width: parent.width
                                elide: Text.ElideRight
                                text: modelData.sub
                                font.pixelSize: root.fs * 0.85
                                color: here ? root.th.bg : root.th.muted
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- episodes -----------------------------------------------------------
    Rectangle {
        id: episodes
        property bool resuming: false           // coming back after an episode: no fade, or the shows page under it shows through for a moment
        FadeIn { active: root.motion && !episodes.resuming }
        anchors.fill: parent
        visible: false
        color: root.th.bg
        z: 70
        focus: false
        property string title: ""
        property var allEps: []                 // every episode, each with its place in the full list (gi)
        property var seasons: []
        property var seasonRows: []
        property int season: -1                 // -1: the list of seasons (a show with several)
        property string poster: ""
        property string rating: ""
        property string trailerUrl: ""
        readonly property bool several: seasons.length > 1 || (seasons.length === 1 && trailerUrl !== "")     // one season with a trailer gets the list too
        readonly property bool inSeasons: several && season < 0
        function show(t, list) {
            if (search.visible && search.back) search.visible = false      // opened from a search that was waiting
            backend.clearTrailerError()
            title = t
            var l = []
            for (var i = 0; i < list.length; i++) {
                var o = {}
                for (var k in list[i]) o[k] = list[i][k]
                o.gi = i
                l.push(o)
            }
            allEps = l
            var ss = []
            for (var j = 0; j < l.length; j++) if (ss.indexOf(l[j].season) < 0) ss.push(l[j].season)
            ss.sort(function (a, b) { return a - b })
            seasons = ss
            var rows = []
            for (var s = 0; s < ss.length; s++) {
                var n = 0, d = 0
                for (var m = 0; m < l.length; m++)
                    if (l[m].season === ss[s]) { n++; if (l[m].seen === true) d++ }
                rows.push({season: ss[s], count: n, done: d})
            }
            trailerUrl = backend.seriesTrailer()
            if (trailerUrl !== "") rows.push({season: -1, count: 0, done: 0, trailer: true})
            seasonRows = rows
            poster = backend.seriesIcon()
            rating = backend.seriesRating()
            var last = backend.episodeLastIndex()
            seasons = ss
            if (!several) openSeason(ss.length ? ss[0] : 0, last)
            else {                      // several seasons (or one with a trailer): always the list of seasons, on the one watched last
                season = -1
                var at = 0
                if (last >= 0 && last < l.length)
                    for (var r = 0; r < ss.length; r++) if (ss[r] === l[last].season) at = r
                seasonList.currentIndex = at
            }
            visible = true
            forceActiveFocus()
        }
        // The episodes of one season, opened on the one watched last if it is in it.
        function openSeason(n, last) {
            season = n
            var f = []
            for (var i = 0; i < allEps.length; i++) if (allEps[i].season === n) f.push(allEps[i])
            epsList.model = f
            var at = 0
            for (var j = 0; j < f.length; j++) if (f[j].gi === last) at = j
            epsList.currentIndex = at
        }
        function playCurrent() {
            var m = epsList.model
            if (m && epsList.currentIndex >= 0 && epsList.currentIndex < m.length) {
                var e = m[epsList.currentIndex]
                var opts = backend.episodeOptions(e.gi)
                if (opts.length > 0)            // stopped part way: carry on, or start again
                    resumeMenu.open(e.gi, (e.title ? "Episode " + e.num + " - " + e.title : "Episode " + e.num), opts, true)
                else backend.playEpisode(e.gi)
            }
        }
        property bool comeBack: false           // an episode is playing that was started from this list
        property int backSeason: -1
        property int backGi: -1
        function close() {
            visible = false
            nav.forceActiveFocus()
        }
        // The list again after an episode: marks refreshed, on the same season and the episode that was playing.
        function reopen() {
            comeBack = false
            var list = backend.refreshedEpisodes()
            if (!list || list.length === 0) return
            resuming = true
            show(title, list)
            resuming = false
            if (several && backSeason >= 0) openSeason(backSeason, backGi)
            else if (!several && backGi >= 0) {
                for (var j = 0; j < epsList.model.length; j++) if (epsList.model[j].gi === backGi) epsList.currentIndex = j
            }
        }
        MouseArea { anchors.fill: parent }
        Keys.onPressed: (e) => {
            var k = e.key
            var lv = inSeasons ? seasonList : epsList
            if (k === Qt.Key_Up) lv.currentIndex = Math.max(0, lv.currentIndex - 1)
            else if (k === Qt.Key_Down) lv.currentIndex = Math.min(lv.count - 1, lv.currentIndex + 1)
            else if (k === Qt.Key_PageUp) lv.currentIndex = Math.max(0, lv.currentIndex - 8)
            else if (k === Qt.Key_PageDown) lv.currentIndex = Math.min(lv.count - 1, lv.currentIndex + 8)
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) {
                if (inSeasons) {
                    if (seasonList.currentIndex >= 0) {
                        var sr = seasonRows[seasonList.currentIndex]
                        if (sr.trailer) backend.playTrailer(trailerUrl)
                        else openSeason(sr.season, backend.episodeLastIndex())
                    }
                } else playCurrent()
            } else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Left) {
                if (several && !inSeasons) {        // back from a season to the seasons
                    for (var i = 0; i < seasonRows.length; i++)
                        if (seasonRows[i].season === season) seasonList.currentIndex = i
                    season = -1
                } else {
                    close()
                    if (search.back) search.resume()
                }
            }
            e.accepted = true
        }
        readonly property real panelW: Math.min(root.fs * 78, width * 0.94)
        readonly property real panelX: (width - panelW) / 2
        readonly property real topY: Math.max(root.fs, height * 0.05)
        readonly property var ep: {
            if (inSeasons) return null
            var m = epsList.model
            return (m && epsList.currentIndex >= 0 && epsList.currentIndex < m.length)
                   ? m[epsList.currentIndex] : null
        }
        Text {
            id: epsHead
            x: episodes.panelX
            y: episodes.topY
            width: Math.min(epsHeadProbe.implicitWidth, episodes.panelW - (epsRating.visible ? epsRating.width + root.fs * 1.2 : 0))
            text: epsHeadProbe.text
            elide: Text.ElideRight
            font.pixelSize: root.fs * 1.9
            font.bold: true
            color: root.th.text
        }
        Text {
            id: epsHeadProbe
            visible: false
            text: episodes.title + (!episodes.inSeasons ? " - " + (episodes.season === 0 ? "Specials" : "Season " + episodes.season) : "")
            font.pixelSize: root.fs * 1.9
            font.bold: true
        }
        Text {                                  // the show's rating, beside its title
            id: epsRating
            visible: episodes.rating !== ""
            x: epsHead.x + epsHead.width + root.fs * 0.9
            y: epsHead.y + epsHead.baselineOffset - baselineOffset
            text: "\u2605 " + episodes.rating
            font.pixelSize: root.fs * 1.9
            font.bold: true
            color: root.accent
        }
        ListView {                              // the episodes, each with its picture
            id: epsList
            x: episodes.panelX
            y: episodes.topY + root.fs * 3
            width: episodes.panelW * 0.56
            height: parent.height - y - root.fs
            visible: !episodes.inSeasons
            clip: true
            highlightMoveDuration: 0
            spacing: root.fs * 0.3 * root.menuPad
            cacheBuffer: 400
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            delegate: Rectangle {
                id: erow2
                width: epsList.width
                height: root.fs * (1.0 + 2.4 * root.menuPad)
                radius: root.cr * root.fs * 0.5
                readonly property bool cur: ListView.isCurrentItem
                color: cur ? root.cellSel : root.th.surface
                MouseArea {
                    anchors.fill: parent
                    onClicked: { epsList.currentIndex = index; episodes.playCurrent() }
                }
                Rectangle {
                    id: thumb
                    x: root.fs * 0.5
                    anchors.verticalCenter: parent.verticalCenter
                    height: parent.height - root.fs * 0.8
                    width: height * 16 / 9
                    radius: root.cr * root.fs * 0.3
                    color: erow2.cur ? Qt.rgba(1, 1, 1, 0.22) : root.th.field
                    clip: true
                    Text {
                        anchors.centerIn: parent
                        visible: timg.status !== Image.Ready
                        text: modelData.num
                        font.pixelSize: parent.height * 0.4
                        font.bold: true
                        color: erow2.cur ? root.th.bg : root.th.faint
                    }
                    RoundImage {
                        id: timg
                        anchors.fill: parent
                        radius: thumb.radius
                        source: modelData.icon || ""
                        asynchronous: true
                        cache: true
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.height: 270
                    }
                }
                Column {
                    y: thumb.y - root.fs * 0.1              // the first line level with the top of the picture
                    x: thumb.x + thumb.width + root.fs * 0.8
                    width: parent.width - x - root.fs * (modelData.seen ? 2.6 : 0.8)
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: "Episode " + modelData.num + (modelData.title && modelData.title !== "Episode " + modelData.num
                                                           ? " - " + modelData.title : "")
                        font.pixelSize: root.fs * 1.15
                        font.bold: true
                        color: erow2.cur ? root.th.bg : root.th.text
                    }
                    Text {                      // where it stopped
                        width: parent.width
                        visible: !!modelData.stop
                        height: visible ? implicitHeight : 0
                        elide: Text.ElideRight
                        text: "Stopped at " + modelData.stop
                        font.pixelSize: root.fs * 0.8
                        color: erow2.cur ? root.th.bg : root.accent
                    }
                }
                Text {                          // watched to the end
                    visible: modelData.seen === true
                    anchors.right: parent.right
                    anchors.rightMargin: root.fs * 0.8
                    anchors.verticalCenter: parent.verticalCenter
                    text: "\u2713"
                    font.pixelSize: root.fs * 1.5
                    font.bold: true
                    color: erow2.cur ? root.th.bg : root.accent
                }
            }
        }
        Text {                                  // why a trailer would not play, under the seasons
            visible: episodes.inSeasons && backend.trailerError !== ""
            x: episodes.panelX
            y: seasonList.y + seasonList.height - height
            width: episodes.panelW * 0.56
            wrapMode: Text.Wrap
            text: backend.trailerError
            font.pixelSize: root.fs
            color: root.th.warn ? root.th.warn : "#ff8a80"
        }
        ListView {                              // a show with several seasons: its seasons first
            id: seasonList
            x: episodes.panelX
            y: epsList.y
            width: epsList.width
            height: epsList.height
            visible: episodes.inSeasons
            clip: true
            highlightMoveDuration: 0
            spacing: root.fs * 0.3 * root.menuPad
            model: episodes.seasonRows
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            delegate: Rectangle {
                width: seasonList.width
                height: root.fs * (1.0 + 2.2 * root.menuPad)
                radius: root.cr * root.fs * 0.5
                readonly property bool cur: ListView.isCurrentItem
                color: cur ? root.cellSel : root.th.surface
                MouseArea {
                    anchors.fill: parent
                    onClicked: { seasonList.currentIndex = index
                                 if (modelData.trailer) backend.playTrailer(episodes.trailerUrl)
                                 else episodes.openSeason(modelData.season, backend.episodeLastIndex()) }
                }
                Busy {                          // while the trailer is being found
                    visible: !!modelData.trailer && backend.trailerBusy
                    size: root.fs * 1.4
                    anchors.right: parent.right
                    anchors.rightMargin: root.fs * 1.2
                    anchors.verticalCenter: parent.verticalCenter
                    color: parent.cur ? root.th.bg : root.th.text
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: root.fs * 1.2
                    width: parent.width - root.fs * 4
                    Text {
                        width: parent.width
                        text: modelData.trailer ? (backend.trailerBusy ? "Loading trailer..." : "\u25B6  Watch trailer")
                              : modelData.season === 0 ? "Specials" : "Season " + modelData.season
                        font.pixelSize: root.fs * 1.25
                        font.bold: true
                        color: parent.parent.cur ? root.th.bg : root.th.text
                    }
                    Text {
                        visible: !modelData.trailer
                        width: parent.width
                        text: modelData.count + (modelData.count === 1 ? " episode" : " episodes")
                              + (modelData.done > 0 ? "   \u2022   " + modelData.done + " watched" : "")
                        font.pixelSize: root.fs * 0.85
                        color: parent.parent.cur ? root.th.bg : root.th.muted
                    }
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: root.fs * 1.2
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !modelData.trailer
                    text: "\u203A"
                    font.pixelSize: root.fs * 1.6
                    color: parent.cur ? root.th.bg : root.th.faint
                }
            }
        }
        Item {                                  // the show's poster beside its seasons
            x: episodes.panelX + episodes.panelW * 0.56 + root.fs * 1.5
            y: epsList.y
            width: episodes.panelW * 0.44 - root.fs * 1.5
            height: epsList.height
            visible: episodes.inSeasons
            Rectangle {
                id: posterBox
                readonly property real ph: Math.min(parent.width * 1.5, parent.height - root.fs * 2.5)
                width: ph / 1.5
                height: ph
                radius: root.cr * root.fs * 0.6
                color: root.th.field
                clip: true
                RoundImage {
                    anchors.fill: parent
                    radius: posterBox.radius
                    source: episodes.poster
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.height: 720
                }
            }
            Text {
                y: posterBox.height + root.fs * 0.5
                text: episodes.seasons.length + (episodes.seasons.length === 1 ? " season" : " seasons") + "   \u2022   " + episodes.allEps.length + " episodes"
                font.pixelSize: root.fs * 0.9
                color: root.accent
            }
        }
        Item {                                  // the chosen episode, larger
            x: episodes.panelX + episodes.panelW * 0.56 + root.fs * 1.5
            y: epsList.y
            width: episodes.panelW * 0.44 - root.fs * 1.5
            height: epsList.height
            visible: episodes.ep !== null
            Rectangle {
                id: bigThumb
                // the full width of the panel, at its own 16:9 so nothing is cut off; no taller than about half the panel
                width: Math.min(parent.width, parent.height * 0.5 * 16 / 9)
                height: width * 9 / 16
                radius: root.cr * root.fs * 0.6
                color: root.th.field
                clip: true
                RoundImage {
                    anchors.fill: parent
                    radius: bigThumb.radius
                    source: episodes.ep ? (episodes.ep.big || episodes.ep.icon || "") : ""
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 1280
                }
            }
            Text {
                id: epTitle
                y: bigThumb.height + root.fs * 0.7
                width: parent.width
                elide: Text.ElideRight
                text: episodes.ep ? (episodes.ep.title ? episodes.ep.title : "Episode " + episodes.ep.num) : ""
                font.pixelSize: root.fs * 1.2
                font.bold: true
                color: root.th.text
            }
            InfoRows {                          // Runtime, Aired, then what the provider says about the file, in two columns
                id: epInfo
                y: epTitle.y + epTitle.height + root.fs * 0.4
                width: parent.width
                columns: 2
                fs: root.fs
                size: 0.85
                labelWidth: root.fs * 4.6
                labelColor: root.th.text2
                valueColor: root.accent
                rows: {
                    var e = episodes.ep
                    if (!e) return []
                    var r = []
                    if (e.dur) r.push({label: "Runtime", value: e.dur})
                    if (e.air) r.push({label: "Aired", value: e.air})
                    var f = e.fileRows && e.fileRows.length ? e.fileRows
                            : (e.ext ? [{label: "Container", value: e.ext.toUpperCase()}] : [])
                    for (var i = 0; i < f.length; i++) r.push(f[i])
                    return r
                }
            }
            Text {
                id: epPlot
                y: epInfo.y + epInfo.height + root.fs * 1.0      // a clear gap under the details
                width: parent.width
                wrapMode: Text.Wrap
                // as many lines as fit in what is left of the panel
                maximumLineCount: Math.max(2, Math.floor((parent.height - y - root.fs * 0.5) / (root.fs * 0.95 * 1.3)))
                elide: Text.ElideRight
                text: episodes.ep ? episodes.ep.plot : ""
                font.pixelSize: root.fs * 0.95
                color: root.th.muted
            }
        }
    }


    // the guide darkens as the picture grows over it, and clears as the picture shrinks back
    Rectangle {
        z: 19
        anchors.fill: parent
        color: "black"
        opacity: videoHost.p
        visible: videoHost.p > 0.001 && videoHost.p < 0.999
    }
    // ---- the video, small in the guide and full screen on Enter ----------
    Item {
        id: videoHost
        // While it grows or shrinks it is over the guide; small and at rest it is behind the menus that slide over it.
        z: (root.full || p > 0.001) ? 20 : -1
        property bool animate: false
        // The picture grows out of the preview tile to fill the window, and shrinks back into it (Animations on). p is how far: 0 = in the
        // tile, 1 = full screen. Only p is eased, so the small picture still follows the menus sliding over the guide exactly.
        readonly property bool tileKind: !backend.current.vod || backend.current.catchup === true        // a channel, or a catch-up on one, can be the small picture; a film cannot
        readonly property bool tileShown: root.isTv && !root.guideOnly && tileKind && !groupView.visible
        property real p: root.full ? 1 : 0
        Behavior on p { enabled: root.motion && videoHost.tileShown
                        NumberAnimation { duration: 320; easing.type: Easing.InOutCubic } }
        visible: backend.embedded && backend.playing
                 && (root.full || p > 0.001 || (root.isTv && !root.guideOnly && tileKind
                                   && !groupView.visible))
        x: (1 - p) * (content.x + preview.x)
        y: (1 - p) * preview.y
        width: preview.width + (root.width - preview.width) * p
        height: preview.height + (root.height - preview.height) * p
        Rectangle { anchors.fill: parent; color: "black" }
        MouseArea {
            anchors.fill: parent
            enabled: root.full
            hoverEnabled: true
            // Only real movement brings the controls up: a pointer that sits still or twitches (or the
            // hover Qt makes up when the picture appears under it) must not keep them over the clock.
            property real lx: -1
            property real ly: -1
            onPositionChanged: (m) => {
                var far = lx < 0 || Math.abs(m.x - lx) + Math.abs(m.y - ly) > 24
                if (far) { lx = m.x; ly = m.y; if (lx >= 0 && Date.now() - root.fullAt > 800) root.showHud() }
            }
            onClicked: root.showHud()
        }
        Binding {
            target: videoLoader.item
            property: "hold"
            value: root.sliding && backend.videoScale < 1          // the picture is only frozen while menus slide on a machine set to a reduced picture; otherwise it keeps playing
            when: videoLoader.item !== null
        }
        Loader {
            id: videoLoader
            anchors.fill: parent
            source: backend.embedded ? "VideoSurface.qml" : ""
            onLoaded: item.failed.connect(function (m) {
                root.full = false
                root.say(m + " Try --player window.")
            })
        }
        // The picture is a plain rectangle, so the tile's rounded corners are painted over it in the window's colour. They open out
        // to square as it grows to fill the window.
        Rectangle {
            id: corners
            // a frame whose inner edge is the rounded corner: border and radius are sized so the hole has radius r
            readonly property real r: (1 - videoHost.p) * root.cr * root.fs * 0.6
            readonly property real b: r + 2
            anchors.fill: parent
            anchors.margins: -b
            z: 2
            visible: r > 0.5
            color: "transparent"
            border.width: b
            border.color: root.th.bg
            radius: r + b
            antialiasing: true
        }
        // Waiting for data: a ring of dots turning, and a word, over the picture.
        Item {
            id: spinner
            anchors.centerIn: parent
            visible: backend.buffering
            property real unit: Math.max(root.fs * 0.2, Math.min(parent.width, parent.height) * 0.011)
            width: unit * 6
            height: unit * 6
            Rectangle {                     // a soft backing so it reads on any picture
                anchors.centerIn: parent
                width: parent.width * 1.5
                height: parent.height * 1.5
                radius: width * 0.14
                color: "#99000000"
            }
            Item {
                id: spinRing
                anchors.fill: parent
                RotationAnimator on rotation {
                    from: 0; to: 360; duration: 1100
                    loops: Animation.Infinite
                    running: spinner.visible
                }
                Repeater {
                    model: 10
                    Rectangle {
                        required property int index
                        width: spinner.unit * 0.7
                        height: width
                        radius: width / 2
                        color: "white"
                        opacity: 0.12 + 0.88 * (index / 9)
                        x: spinRing.width / 2 - width / 2 + Math.cos(index * 2 * Math.PI / 10) * spinner.unit * 2.4
                        y: spinRing.height / 2 - height / 2 + Math.sin(index * 2 * Math.PI / 10) * spinner.unit * 2.4
                    }
                }
            }
        }
    }

    // ---- the on-screen controls over full-screen video --------------------
    PlayerControls {
        id: hud
        app: root
        categoryList: catList
        videoHostItem: videoHost
    }
    Rectangle {
        z: 40
        visible: root.full && toastText.text !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.fs * 5
        width: Math.min(parent.width * 0.8, toastText.implicitWidth + root.fs * 3)
        height: toastText.implicitHeight + root.fs * 1.2
        radius: root.cr * root.fs * 0.5
        color: root.hv.toastBg
        Text {
            id: toastText
            anchors.fill: parent
            anchors.margins: root.fs * 0.6
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: root.note !== "" ? root.note : (root.problemShown ? root.problemShown : "")
            font.pixelSize: root.fs * 1.1
            color: "#ffb4a8"
        }
    }
    Timer {                 // the Info tab keeps counting
        interval: 1000
        repeat: true
        running: root.full && root.menuOn && root.menuTab === 4
        onTriggered: root.refreshRows()
    }
    Timer {
        id: menuTimer
        interval: 250
        onTriggered: root.refreshRows()
    }
    TrackMenu {
        id: trackMenu
        app: root
        refreshTimer: menuTimer
    }
    Timer {
        id: hudTimer
        interval: backend.hudSeconds * 1000
        onTriggered: root.hudOn = false
    }

    // ---- first-launch splash ---------------------------------------------
    Splash {
        id: splash
        app: root
    }

    // ---- settings ---------------------------------------------------------
    Lazy {
        id: settings
        z: 75
        sourceComponent: SettingsScreen {
            FadeIn { active: root.motion }
            th: root.th
            fs: root.fs
            pad: root.menuPad
            cr: root.cr
            onPlaylistsRequested: playlists.get().open()
            onFavouritesRequested: favourites.get().open()
        }
    }

    Text {
        z: 10
        anchors.centerIn: parent
        width: parent.width * 0.7
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: root.booted && backend.playlists.length === 0
                 && !setup.shown && !playlists.shown
        text: "No playlist yet.\nPress F2, or open Settings \u2192 Playlists, to add one."
        font.pixelSize: root.fs * 1.5
        color: root.th.muted
    }

    ChannelMenu {
        id: chanMenu
        FadeIn { active: root.motion }
        th: root.th
        fs: root.fs
        cr: root.cr
        z: 78
        onClosed: nav.forceActiveFocus()
    }

    // The whole description on one screen (Up past the sort bar, then Enter)
    DetailsFull {
        id: detailsFull
        app: root
        navItem: nav
    }

    VodMenu {
        id: vodMenu
        FadeIn { active: root.motion }
        th: root.th
        fs: root.fs
        cr: root.cr
        z: 78
        onClosed: nav.forceActiveFocus()
        onPicked: (action, index) => {
            if (action === "fav") backend.toggleVodFavourite(index)
            else if (action === "info") detailsFull.open()
        }
    }

    MovieInfo {
        id: movieInfo
        FadeIn { active: root.motion }
        th: root.th
        fs: root.fs
        cr: root.cr
        selColor: root.cellSel
        d: backend.detail || ({})
        property bool fromSearch: false
        z: fromSearch ? 85 : 77            // opened from the search it has to be over it
        onClosed: { if (fromSearch && search.visible) search.forceActiveFocus(); else nav.forceActiveFocus() }
        onResumeAsked: (i, t, o) => resumeMenu.open(i, t, o)
    }

    ResumeMenu {
        id: resumeMenu
        FadeIn { active: root.motion }
        th: root.th
        fs: root.fs
        cr: root.cr
        z: 90
        onClosed: { if (movieInfo.visible) movieInfo.forceActiveFocus(); else if (episodes.visible) episodes.forceActiveFocus(); else if (movieInfo.fromSearch && search.visible) search.forceActiveFocus(); else nav.forceActiveFocus() }
    }

    Lazy {
        id: library
        z: 80
        sourceComponent: LibraryScreen {
            FadeIn { active: root.motion }
            th: root.th
            fs: root.fs
            cr: root.cr
            onClosed: nav.forceActiveFocus()
            onPlayed: { library.item.backCur = library.item.cur; library.item.comeBack = true; root.full = true; root.showHud() }
        }
    }

    Lazy {
        id: favourites
        z: 79
        sourceComponent: FavouritesScreen {
            FadeIn { active: root.motion }
            th: root.th
            fs: root.fs
            pad: root.menuPad
            cr: root.cr
            onClosed: {
                if (settings.shown) settings.item.forceActiveFocus()
                else nav.forceActiveFocus()
            }
        }
    }

    Lazy {
        id: playlists
        z: 80
        sourceComponent: PlaylistsScreen {
            FadeIn { active: root.motion }
            th: root.th
            fs: root.fs
            pad: root.menuPad
            cr: root.cr
            onAddRequested: setup.get().open(false, "")
            onEditRequested: (pid) => setup.get().openEdit(backend.playlistDetails(pid))
            onClosed: {         // back to Settings when it was opened from there
                if (settings.shown) settings.item.forceActiveFocus()
                else nav.forceActiveFocus()
            }
        }
    }

    ImportOverlay {
        id: importScreen
        z: 120
        th: root.th
        fs: root.baseFs
        active: backend.importing
        text: backend.importText
        fraction: backend.importFraction
        onSkipped: backend.skipImport()
        onActiveChanged: if (!active) nav.forceActiveFocus()
    }

    UpdateDialog {
        id: updateDialog
        z: 130
        th: root.th
        fs: root.fs
        cr: root.cr
        onClosed: { if (settings.shown) settings.item.forceActiveFocus(); else nav.forceActiveFocus() }
    }

    Lazy {
        id: setup
        z: 100
        sourceComponent: SetupForm {
            FadeIn { active: root.motion }
            th: root.th
            fs: root.baseFs
            cr: root.cr
            kinds: backend.sourceKinds
            refreshes: backend.refreshChoices
            onSubmitted: (kind, server, user, password, name, mac, epg, refresh) =>
                         backend.submitSource(kind, server, user, password, name, mac, epg, refresh)
            onEdited: (pid, kind, server, user, password, name, mac, epg, refresh) =>
                      backend.updateSource(pid, kind, server, user, password, name, mac, epg, refresh)
            onClosed: {
                if (playlists.shown) playlists.item.forceActiveFocus()
                else nav.forceActiveFocus()
            }
        }
    }
}
