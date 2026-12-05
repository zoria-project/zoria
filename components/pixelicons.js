.pragma library
// Which of the bundled pixel icons (assets/pixel-icons) suits an application: first match wins, by words in its name or icon.
const kinds = [
    ["terminal", /terminal|alacritty|konsole|kitty|xterm|foot|wezterm|shell|console/],
    ["trash", /trash|recycl|waste/],
    ["mail", /mail|thunderbird|geary|evolution|kmail/],
    ["globe", /firefox|browser|chrom|brave|vivaldi|epiphany|librewolf|zen|web|internet|network|wi-?fi/],
    ["folder", /files|file manager|nemo|dolphin|thunar|nautilus|pcmanfm|folder|home/],
    ["note", /music|audio|sound|player|spotify|vlc|rhythmbox|media|mpv|cava/],
    ["gamepad", /game|steam|lutris|retroarch|heroic|minecraft/],
    ["palette", /gimp|inkscape|krita|paint|graphic|image|photo|blender|draw|avvie/],
    ["calculator", /calc/],
    ["gear", /setting|preferences|config|tuner|setup|control/],
    ["monitor", /monitor|htop|btop|system|task|resource/],
    ["disk", /disk|drive|storage|usb|bleach/],
    ["document", /office|writer|document|text|editor|kate|notes|pdf|reader|libre|code/]
]

function kind(text) {
    const t = String(text || "").toLowerCase()
    for (const [name, re] of kinds) if (re.test(t)) return name
    return ""
}
