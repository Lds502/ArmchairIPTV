package app.armchair.tv

import androidx.compose.ui.graphics.Color

private fun c(h: String): Color {
    val s = h.removePrefix("#")
    return Color(if (s.length == 6) (0xFF000000L or s.toLong(16)) else s.toLong(16))
}

class Pal(val id: String, val name: String, val bg: Color, val bgAlt: Color, val text: Color, val text2: Color, val muted: Color, val faint: Color,
          val line: Color, val cell: Color, val cellLo: Color, val cellHi: Color, val surface: Color, val field: Color, val accent: Color,
          val sel: Color, val popup: Color, val warn: Color,
          /** Made from four colours that are used as given (see [exactPal]); the rest is worked out from them. */
          val exact: Boolean = false)

/** A theme given as four colours, which are used exactly as written; everything else is derived from them (see refine in Theme.kt). */
private fun exactPal(id: String, name: String, bg: String, text: String, accent: String, surface: String): Pal {
    val b = c(bg); val x = c(text); val a = c(accent); val s = c(surface)
    return Pal(id, name, b, b, x, x, x, x, x, b, b, b, s, b, a, x, b, a, exact = true)
}

/** The desktop app's themes, colour for colour. */
val THEMES: List<Pal> = listOf(
    Pal("graphite", "Graphite", c("#121214"), c("#0a0a0b"), c("#ececf0"), c("#c5c5cd"), c("#8f8f9b"), c("#686873"), c("#34343c"), c("#1c1c20"), c("#1a1a1e"), c("#2a2a30"), c("#26262b"), c("#1b1b1f"), c("#58a6ff"), c("#ececf0"), c("#f21a1a1e"), c("#ff8a80")),
    Pal("midnight", "Midnight", c("#0d1220"), c("#0a0f1c"), c("#e6edf3"), c("#c9d3e6"), c("#8b97b2"), c("#6e7a96"), c("#34425f"), c("#1d2740"), c("#16203a"), c("#2f3d5c"), c("#243049"), c("#1a2236"), c("#4cc2ff"), c("#e9eef8"), c("#f2101728"), c("#ff8a80")),
    Pal("oled", "OLED black", c("#000000"), c("#000000"), c("#f2f2f2"), c("#cfcfcf"), c("#8a8a8a"), c("#5f5f5f"), c("#2b2b2b"), c("#121212"), c("#101010"), c("#202020"), c("#1a1a1a"), c("#0f0f0f"), c("#4cc2ff"), c("#f2f2f2"), c("#f2111111"), c("#ff8a80")),
    Pal("ember", "Ember", c("#15110e"), c("#0d0a08"), c("#f1ebe4"), c("#d1c7bc"), c("#998d80"), c("#6f655b"), c("#3b322a"), c("#211a15"), c("#1d1713"), c("#30261f"), c("#2a211b"), c("#1c1612"), c("#ff9f43"), c("#f1ebe4"), c("#f2201914"), c("#ff8a80")),
    Pal("violet", "Violet", c("#110f17"), c("#0a090e"), c("#ece9f4"), c("#c8c2d8"), c("#9189a8"), c("#6a6382"), c("#353048"), c("#1c1928"), c("#181523"), c("#2a2540"), c("#252036"), c("#1a1726"), c("#a78bfa"), c("#ece9f4"), c("#f2191625"), c("#ff8a80")),
    Pal("forest", "Forest", c("#0e1511"), c("#080d0a"), c("#e8f1ea"), c("#c3d2c7"), c("#8aa08f"), c("#66796b"), c("#2c3d31"), c("#18231c"), c("#141d18"), c("#25352b"), c("#1f2e25"), c("#131b16"), c("#4ade80"), c("#e8f1ea"), c("#f2121a15"), c("#ff8a80")),
    Pal("ocean", "Ocean", c("#0b1618"), c("#060e10"), c("#e4f2f2"), c("#bdd6d7"), c("#84a3a6"), c("#617d80"), c("#274247"), c("#142428"), c("#101d20"), c("#1f3a40"), c("#1a3035"), c("#0f1c1f"), c("#2dd4bf"), c("#e4f2f2"), c("#f20e1b1e"), c("#ff8a80")),
    Pal("crimson", "Crimson", c("#180d0f"), c("#0f0709"), c("#f4e9ea"), c("#d6bfc2"), c("#a08589"), c("#765f63"), c("#40262b"), c("#241518"), c("#1f1114"), c("#352024"), c("#2c1a1e"), c("#1c1114"), c("#ff5a5f"), c("#f4e9ea"), c("#f2201316"), c("#ffb4a8")),
    Pal("rose", "Rose", c("#170e14"), c("#0e080c"), c("#f5e9f0"), c("#d8c0cf"), c("#a3879a"), c("#7b6074"), c("#40283a"), c("#23151e"), c("#1e111a"), c("#352030"), c("#2c1a27"), c("#1b1119"), c("#f472b6"), c("#f5e9f0"), c("#f21f121a"), c("#ff8a80")),
    Pal("contrast", "High contrast", c("#000000"), c("#000000"), c("#ffffff"), c("#ffffff"), c("#d0d0d0"), c("#a0a0a0"), c("#8a8a8a"), c("#101010"), c("#0a0a0a"), c("#262626"), c("#1c1c1c"), c("#000000"), c("#ffe600"), c("#ffe600"), c("#f2000000"), c("#ff9a8a")),
    Pal("light", "Light", c("#f3f4f7"), c("#e6e8ee"), c("#15171c"), c("#363944"), c("#5d6270"), c("#8a8f9c"), c("#c9cdd6"), c("#e3e6ec"), c("#e9ecf1"), c("#d5d9e2"), c("#dfe2e9"), c("#ffffff"), c("#0b63d6"), c("#15171c"), c("#f2ffffff"), c("#c62828")),
    Pal("paper", "Paper", c("#f5efe3"), c("#ebe3d3"), c("#2a2118"), c("#4a3f33"), c("#7a6c5b"), c("#a39682"), c("#d5c9b3"), c("#e8dfcc"), c("#ece4d3"), c("#ddd2ba"), c("#e4dac4"), c("#fbf7ee"), c("#b4531a"), c("#2a2118"), c("#f2fbf7ee"), c("#b3261e")),
    Pal("nord", "Nord", c("#2e3440"), c("#272c36"), c("#eceff4"), c("#c6cad0"), c("#969ba3"), c("#70757f"), c("#494e59"), c("#393f4b"), c("#353b46"), c("#494e59"), c("#414752"), c("#20242d"), c("#88c0d0"), c("#eceff4"), c("#f22e3440"), c("#ff8a80")),
    Pal("dracula", "Dracula", c("#282a36"), c("#21222c"), c("#f8f8f2"), c("#cecfcc"), c("#9a9b9d"), c("#717278"), c("#454750"), c("#343641"), c("#2f313d"), c("#454750"), c("#3d3f49"), c("#1c1d26"), c("#bd93f9"), c("#f8f8f2"), c("#f2282a36"), c("#ff8a80")),
    Pal("gruvbox", "Gruvbox (dark)", c("#282828"), c("#1d2021"), c("#ebdbb2"), c("#c4b796"), c("#938a74"), c("#6c6758"), c("#43413b"), c("#343330"), c("#2f2e2d"), c("#43413b"), c("#3c3a36"), c("#1c1c1c"), c("#fabd2f"), c("#ebdbb2"), c("#f2282828"), c("#ff8a80")),
    Pal("solardark", "Solarized (dark)", c("#002b36"), c("#00212b"), c("#93a1a1"), c("#76898c"), c("#516c71"), c("#33545b"), c("#153c45"), c("#09323c"), c("#052f3a"), c("#153c45"), c("#0f3741"), c("#001e26"), c("#2aa198"), c("#93a1a1"), c("#f2002b36"), c("#ff8a80")),
    Pal("mocha", "Catppuccin (mocha)", c("#1e1e2e"), c("#181825"), c("#cdd6f4"), c("#aab1cc"), c("#7e839b"), c("#5b5e73"), c("#36384a"), c("#28293a"), c("#242435"), c("#36384a"), c("#303042"), c("#151520"), c("#cba6f7"), c("#cdd6f4"), c("#f21e1e2e"), c("#ff8a80")),
    Pal("tokyo", "Tokyo Night", c("#1a1b26"), c("#16161e"), c("#c0caf5"), c("#9fa7cc"), c("#757b98"), c("#54586e"), c("#313443"), c("#242632"), c("#20212d"), c("#313443"), c("#2b2c3b"), c("#12131b"), c("#7aa2f7"), c("#c0caf5"), c("#f21a1b26"), c("#ff8a80")),
    Pal("rosepine", "Rosé Pine", c("#191724"), c("#16141f"), c("#e0def4"), c("#b8b6ca"), c("#868496"), c("#5f5d6d"), c("#353341"), c("#252330"), c("#201e2b"), c("#353341"), c("#2d2b39"), c("#121019"), c("#ebbcba"), c("#e0def4"), c("#f2191724"), c("#ff8a80")),
    Pal("onedark", "One Dark", c("#282c34"), c("#21252b"), c("#abb2bf"), c("#9197a3"), c("#707680"), c("#565b65"), c("#3a3f47"), c("#30343c"), c("#2d3139"), c("#3a3f47"), c("#353942"), c("#1c1f24"), c("#61afef"), c("#abb2bf"), c("#f2282c34"), c("#ff8a80")),
    Pal("everforest", "Everforest", c("#2d353b"), c("#232a2e"), c("#d3c6aa"), c("#b2a994"), c("#888578"), c("#676862"), c("#44494b"), c("#373e42"), c("#333a3f"), c("#44494b"), c("#3e4446"), c("#202529"), c("#a7c080"), c("#d3c6aa"), c("#f22d353b"), c("#ff8a80")),
    Pal("kanagawa", "Kanagawa", c("#1f1f28"), c("#16161d"), c("#dcd7ba"), c("#b6b29d"), c("#878478"), c("#615f5b"), c("#39393c"), c("#2a2a31"), c("#26252d"), c("#39393c"), c("#323137"), c("#16161c"), c("#7e9cd8"), c("#dcd7ba"), c("#f21f1f28"), c("#ff8a80")),
    Pal("synthwave", "Synthwave", c("#241b2f"), c("#1a1423"), c("#f4eefc"), c("#cac4d3"), c("#968fa0"), c("#6d6577"), c("#41394c"), c("#30283b"), c("#2b2236"), c("#41394c"), c("#393044"), c("#191321"), c("#ff7edb"), c("#f4eefc"), c("#f2241b2f"), c("#ff8a80")),
    Pal("amber", "Amber terminal", c("#0d0a00"), c("#080600"), c("#ffb000"), c("#cf8f00"), c("#926500"), c("#624400"), c("#2f2100"), c("#1c1400"), c("#151000"), c("#2f2100"), c("#251b00"), c("#090700"), c("#ffb000"), c("#ffb000"), c("#f20d0a00"), c("#ff8a80")),
    Pal("espresso", "Espresso", c("#1f1612"), c("#150f0c"), c("#e8d9c9"), c("#c0b2a4"), c("#8e8177"), c("#655a52"), c("#3b312c"), c("#2b221d"), c("#261d18"), c("#3b312c"), c("#332a24"), c("#160f0d"), c("#d9a066"), c("#e8d9c9"), c("#f21f1612"), c("#ff8a80")),
    Pal("aurora", "Aurora", c("#14152b"), c("#0f1022"), c("#e6e8ff"), c("#bcbed5"), c("#8889a0"), c("#5e5f75"), c("#313349"), c("#212238"), c("#1b1c32"), c("#313349"), c("#292a40"), c("#0e0f1e"), c("#8fa3ff"), c("#e6e8ff"), c("#f214152b"), c("#ff8a80")),
    Pal("latte", "Catppuccin (latte)", c("#eff1f5"), c("#e6e9ef"), c("#4c4f69"), c("#6d6f85"), c("#8d90a1"), c("#b6b8c4"), c("#d8dae1"), c("#e5e7ed"), c("#e9ebf0"), c("#d8dae1"), c("#dfe1e7"), c("#f9fafc"), c("#8839ef"), c("#4c4f69"), c("#f2eff1f5"), c("#c62828")),
    Pal("solarlight", "Solarized (light)", c("#fdf6e3"), c("#eee8d5"), c("#586e75"), c("#79898b"), c("#9aa4a1"), c("#c3c6bc"), c("#e6e3d4"), c("#f3eedc"), c("#f7f1df"), c("#e6e3d4"), c("#ece8d8"), c("#fefcf5"), c("#268bd2"), c("#586e75"), c("#f2fdf6e3"), c("#c62828")),
    Pal("sand", "Sand", c("#efe6d4"), c("#e3d8c2"), c("#3b3224"), c("#5f5647"), c("#837a6a"), c("#b0a796"), c("#d6cdbb"), c("#e4dbc9"), c("#e9e0ce"), c("#d6cdbb"), c("#ddd4c2"), c("#f9f6f0"), c("#b7791f"), c("#3b3224"), c("#f2efe6d4"), c("#c62828")),
    Pal("sky", "Sky", c("#e8f1fb"), c("#d9e7f6"), c("#12263f"), c("#3d4f65"), c("#68778a"), c("#9daab9"), c("#cad5e1"), c("#dbe5f0"), c("#e1eaf4"), c("#cad5e1"), c("#d3dde8"), c("#f7fafe"), c("#1e73d8"), c("#12263f"), c("#f2e8f1fb"), c("#c62828")),
    Pal("dawn", "Dawn", c("#fbeff0"), c("#f2e1e3"), c("#3b2328"), c("#614c50"), c("#887578"), c("#b8a8aa"), c("#e0d2d4"), c("#efe3e4"), c("#f4e8e9"), c("#e0d2d4"), c("#e8dbdc"), c("#fef9fa"), c("#d6456b"), c("#3b2328"), c("#f2fbeff0"), c("#c62828")),
    Pal("custom", "Custom", c("#121214"), c("#0a0a0b"), c("#ececf0"), c("#c5c5cd"), c("#8f8f9b"), c("#686873"), c("#34343c"), c("#1c1c20"), c("#1a1a1e"), c("#2a2a30"), c("#26262b"), c("#1b1b1f"), c("#58a6ff"), c("#ececf0"), c("#f21a1a1e"), c("#ff8a80")),
    Pal("monokai", "Monokai", c("#272822"), c("#1b1c18"), c("#f8f8f2"), c("#cecec8"), c("#90908a"), c("#70716b"), c("#4a4a45"), c("#32332d"), c("#2f302a"), c("#41423d"), c("#383934"), c("#191a16"), c("#a6e22e"), c("#f8f8f2"), c("#f2272822"), c("#ff8a80")),
    Pal("ayudark", "Ayu (dark)", c("#0b0e14"), c("#080a0e"), c("#bfbdb6"), c("#9b9a96"), c("#656665"), c("#4a4b4d"), c("#32353a"), c("#171a20"), c("#14161c"), c("#282b30"), c("#1f2127"), c("#07090d"), c("#e6b450"), c("#bfbdb6"), c("#f20b0e14"), c("#ff8a80")),
    Pal("ayumirage", "Ayu (mirage)", c("#1f2430"), c("#161922"), c("#cccac2"), c("#a9a9a5"), c("#767779"), c("#5c5e63"), c("#434751"), c("#2a2f3a"), c("#272c37"), c("#3a3e49"), c("#313641"), c("#14171f"), c("#ffcc66"), c("#cccac2"), c("#f21f2430"), c("#ff8a80")),
    Pal("material", "Material", c("#263238"), c("#1b2327"), c("#eeffff"), c("#c6d6d7"), c("#8a989c"), c("#6c7a7e"), c("#495358"), c("#313c42"), c("#2e393f"), c("#404b50"), c("#374248"), c("#192024"), c("#80cbc4"), c("#eeffff"), c("#f2263238"), c("#ff8a80")),
    Pal("palenight", "Palenight", c("#292d3e"), c("#1d202b"), c("#a6accd"), c("#8d93b0"), c("#686c86"), c("#555970"), c("#4b4f5d"), c("#343848"), c("#303445"), c("#434655"), c("#3a3e4d"), c("#1b1d28"), c("#c792ea"), c("#a6accd"), c("#f2292d3e"), c("#ff8a80")),
    Pal("oceanic", "Oceanic Next", c("#1b2b34"), c("#131e24"), c("#d8dee9"), c("#b2bac5"), c("#7a848e"), c("#5d6a73"), c("#3f4d54"), c("#26363e"), c("#23323b"), c("#36444c"), c("#2d3c44"), c("#121c22"), c("#6699cc"), c("#d8dee9"), c("#f21b2b34"), c("#ff8a80")),
    Pal("cobalt", "Cobalt", c("#193549"), c("#122533"), c("#ffffff"), c("#d1d7db"), c("#8c9aa4"), c("#6a7c89"), c("#3e5566"), c("#243f52"), c("#213c4f"), c("#354d5f"), c("#2b4558"), c("#10222f"), c("#ffc600"), c("#ffffff"), c("#f2193549"), c("#ff8a80")),
    Pal("nightowl", "Night Owl", c("#011627"), c("#010f1b"), c("#d6deeb"), c("#abb6c4"), c("#6c7a89"), c("#4c5c6c"), c("#2a3b4a"), c("#0e2232"), c("#0a1e2f"), c("#1f3241"), c("#152938"), c("#010e19"), c("#82aaff"), c("#d6deeb"), c("#f2011627"), c("#ff8a80")),
    Pal("zenburn", "Zenburn", c("#3f3f3f"), c("#2c2c2c"), c("#dcdccc"), c("#bdbdb0"), c("#8e8e86"), c("#767670"), c("#5e5e5e"), c("#494949"), c("#464646"), c("#565656"), c("#4e4e4e"), c("#292929"), c("#f0dfaf"), c("#dcdccc"), c("#f23f3f3f"), c("#ff8a80")),
    Pal("tomorrow", "Tomorrow Night", c("#1d1f21"), c("#141617"), c("#c5c8c6"), c("#a3a6a5"), c("#717474"), c("#585a5b"), c("#414345"), c("#282a2c"), c("#252729"), c("#383a3c"), c("#2f3133"), c("#131415"), c("#81a2be"), c("#c5c8c6"), c("#f21d1f21"), c("#ff8a80")),
    Pal("horizon", "Horizon", c("#1c1e26"), c("#14151b"), c("#d5d8da"), c("#b0b3b6"), c("#787b80"), c("#5d5f65"), c("#404249"), c("#272931"), c("#24262e"), c("#373940"), c("#2e3037"), c("#121419"), c("#e95678"), c("#d5d8da"), c("#f21c1e26"), c("#ff8a80")),
    Pal("moonlight", "Moonlight", c("#222436"), c("#181926"), c("#c8d3f5"), c("#a7b0cf"), c("#757c96"), c("#5c6179"), c("#454756"), c("#2d2f40"), c("#2a2c3d"), c("#3d3e4e"), c("#343646"), c("#161723"), c("#82aaff"), c("#c8d3f5"), c("#f2222436"), c("#ff8a80")),
    Pal("poimandres", "Poimandres", c("#1b1e28"), c("#13151c"), c("#a6accd"), c("#8a90ac"), c("#60657a"), c("#4c5062"), c("#3f424a"), c("#262933"), c("#232630"), c("#363942"), c("#2d3039"), c("#12141a"), c("#5de4c7"), c("#a6accd"), c("#f21b1e28"), c("#ff8a80")),
    Pal("vesper", "Vesper", c("#101010"), c("#0b0b0b"), c("#ffffff"), c("#cfcfcf"), c("#888888"), c("#646464"), c("#363636"), c("#1c1c1c"), c("#181818"), c("#2d2d2d"), c("#232323"), c("#0a0a0a"), c("#ffc799"), c("#ffffff"), c("#f2101010"), c("#ff8a80")),
    Pal("carbon", "Carbon", c("#161616"), c("#0f0f0f"), c("#f2f4f8"), c("#c6c8cb"), c("#848587"), c("#636465"), c("#3b3b3b"), c("#222222"), c("#1e1e1e"), c("#323232"), c("#292929"), c("#0e0e0e"), c("#78a9ff"), c("#f2f4f8"), c("#f2161616"), c("#ff8a80")),
    Pal("sunset", "Sunset", c("#1f1520"), c("#160f16"), c("#f6e7ee"), c("#cbbdc5"), c("#8a7e87"), c("#6a5e68"), c("#433a44"), c("#2a212b"), c("#271d28"), c("#3a313b"), c("#312832"), c("#140e15"), c("#ff7e5f"), c("#f6e7ee"), c("#f21f1520"), c("#ff8a80")),
    Pal("lava", "Lava", c("#1a0f0a"), c("#120a07"), c("#f5e6df"), c("#c9bbb4"), c("#887a74"), c("#675a55"), c("#3f3531"), c("#251b16"), c("#221713"), c("#352c27"), c("#2c221e"), c("#110a06"), c("#ff4500"), c("#f5e6df"), c("#f21a0f0a"), c("#ff8a80")),
    Pal("neon", "Neon", c("#0a0a14"), c("#07070e"), c("#e8fff9"), c("#bccecb"), c("#798486"), c("#586064"), c("#31313a"), c("#161620"), c("#13131c"), c("#272730"), c("#1e1e27"), c("#06060d"), c("#00ffd0"), c("#e8fff9"), c("#f20a0a14"), c("#ff8a80")),
    Pal("matrix", "Matrix", c("#020b05"), c("#010804"), c("#c9ffd6"), c("#a1ceac"), c("#66856e"), c("#48604e"), c("#2a322d"), c("#0f1712"), c("#0b140e"), c("#202823"), c("#161f19"), c("#010703"), c("#00ff41"), c("#c9ffd6"), c("#f2020b05"), c("#ff8a80")),
    Pal("cyber", "Cyberpunk", c("#120b1f"), c("#0d0816"), c("#ede6ff"), c("#c1bad2"), c("#80788f"), c("#5f586d"), c("#383243"), c("#1e172a"), c("#1a1427"), c("#2e283a"), c("#251f31"), c("#0c0714"), c("#f9f002"), c("#ede6ff"), c("#f2120b1f"), c("#ff8a80")),
    Pal("bubblegum", "Bubblegum", c("#1f1a24"), c("#161219"), c("#fbeaf6"), c("#cfc0cc"), c("#8d828d"), c("#6c636e"), c("#433f47"), c("#2a252f"), c("#27222c"), c("#3a353e"), c("#312c36"), c("#141117"), c("#ff77c8"), c("#fbeaf6"), c("#f21f1a24"), c("#ff8a80")),
    Pal("cocoa", "Cocoa", c("#1c1410"), c("#140e0b"), c("#f2e6da"), c("#c7bcb2"), c("#877d75"), c("#675e57"), c("#403a36"), c("#27201c"), c("#241c18"), c("#37302d"), c("#2e2723"), c("#120d0a"), c("#d9a066"), c("#f2e6da"), c("#f21c1410"), c("#ff8a80")),
    Pal("tealdeep", "Deep Teal", c("#0a1f20"), c("#071616"), c("#e0f4f4"), c("#b5c9ca"), c("#758a8a"), c("#556a6a"), c("#314344"), c("#162a2b"), c("#132728"), c("#273a3b"), c("#1e3132"), c("#061415"), c("#3ddbd9"), c("#e0f4f4"), c("#f20a1f20"), c("#ff8a80")),
    Pal("jade", "Jade", c("#0c1a14"), c("#08120e"), c("#e0f5ec"), c("#b6c9c1"), c("#768880"), c("#566760"), c("#333f3a"), c("#182520"), c("#15221c"), c("#293530"), c("#1f2c27"), c("#08110d"), c("#00c896"), c("#e0f5ec"), c("#f20c1a14"), c("#ff8a80")),
    Pal("midgold", "Midnight Gold", c("#0b0c14"), c("#08080e"), c("#ecebf2"), c("#bfbec6"), c("#7c7c83"), c("#5a5a62"), c("#32333a"), c("#171820"), c("#14151c"), c("#282930"), c("#1f1f27"), c("#07080d"), c("#ffd166"), c("#ecebf2"), c("#f20b0c14"), c("#ff8a80")),
    Pal("githublight", "GitHub (light)", c("#ffffff"), c("#f5f5f5"), c("#1f2328"), c("#4c4f53"), c("#8f9194"), c("#b1b2b4"), c("#d9d9d9"), c("#f2f2f2"), c("#f7f7f7"), c("#e6e6e6"), c("#eeeeee"), c("#ffffff"), c("#0969da"), c("#1f2328"), c("#f2ffffff"), c("#c62828")),
    Pal("gruvlight", "Gruvbox (light)", c("#fbf1c7"), c("#f1e7bf"), c("#3c3836"), c("#625d53"), c("#9c947e"), c("#b8b094"), c("#d5cda9"), c("#eee5bd"), c("#f3eac1"), c("#e2d9b3"), c("#ebe1ba"), c("#fefbee"), c("#af3a03"), c("#3c3836"), c("#f2fdf9e9"), c("#c62828")),
    Pal("ayulight", "Ayu (light)", c("#fafafa"), c("#f0f0f0"), c("#5c6166"), c("#7c8084"), c("#abaeb0"), c("#c3c4c6"), c("#d4d4d4"), c("#eeeeee"), c("#f2f2f2"), c("#e1e1e1"), c("#eaeaea"), c("#fefefe"), c("#ff9940"), c("#5c6166"), c("#f2fdfdfd"), c("#c62828")),
    Pal("dawnrose", "Rosé Pine Dawn", c("#faf4ed"), c("#f0eae4"), c("#575279"), c("#787290"), c("#a8a3b3"), c("#c1bbc4"), c("#d4cfc9"), c("#eee8e1"), c("#f2ede6"), c("#e1dcd5"), c("#eae4de"), c("#fefcfa"), c("#d7827e"), c("#575279"), c("#f2fdfbf8"), c("#c62828")),
    Pal("mintlight", "Mint", c("#eef7f2"), c("#e4ede8"), c("#1c2b24"), c("#46544d"), c("#85918b"), c("#a4b0aa"), c("#cad2ce"), c("#e2ebe6"), c("#e7f0eb"), c("#d6deda"), c("#dfe7e2"), c("#fafdfb"), c("#1b8a5a"), c("#1c2b24"), c("#f2f8fcfa"), c("#c62828")),
    Pal("lavender", "Lavender", c("#f1eefa"), c("#e7e4f0"), c("#2a2540"), c("#524d65"), c("#8e8a9d"), c("#aba8b9"), c("#cdcad4"), c("#e5e2ee"), c("#eae7f2"), c("#d9d6e1"), c("#e1dfea"), c("#fbfafe"), c("#6b4fd3"), c("#2a2540"), c("#f2f9f8fd"), c("#c62828")),
    // more themes: the dark ones first, then the light ones (same colours as the desktop app)
    exactPal("cinema", "Cinema", "#1a0a0c", "#f3e6d3", "#d4a437", "#2e1417"),
    exactPal("royal", "Royal", "#120b24", "#ece6f7", "#e0b84c", "#25183f"),
    exactPal("coral", "Coral Reef", "#0a1d22", "#e6f4f2", "#ff7a66", "#14343a"),
    exactPal("toxic", "Toxic", "#0b0d08", "#eaf0dc", "#c6ff1a", "#1d2214"),
    exactPal("steel", "Steel", "#1b2128", "#e3e8ee", "#9fb4c7", "#2a333d"),
    exactPal("mars", "Mars", "#1c0f0a", "#f3e3da", "#e8602c", "#321c13"),
    exactPal("mono", "Mono", "#101010", "#f0f0f0", "#ffffff", "#232323"),
    exactPal("blueprint", "Blueprint", "#0c2a5a", "#eaf3ff", "#7fd0ff", "#163a74"),
    exactPal("arctic", "Arctic", "#eaf3f8", "#10242e", "#1b8fb8", "#d6e6ef"),
    exactPal("sakura", "Sakura", "#fbeef1", "#3a1e28", "#d6457a", "#f3d9e1"),
    exactPal("sepia", "Sepia", "#efe3cc", "#3b2a18", "#a8571b", "#e2d1b2"),
    exactPal("lagoon", "Lagoon", "#e3f6f3", "#0f2e2b", "#0f9d8a", "#cdebe6"),
    exactPal("sunrise", "Sunrise", "#fff1dc", "#3a2210", "#e5731a", "#f6dfbb"),
)
