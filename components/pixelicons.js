.pragma library
// Which of the bundled pixel icons (assets/pixel-icons and assets/pixel-icons/32) suits an application:
// first match wins, by words in its name or icon.
const kinds = [
    ["terminal", /terminal|alacritty|konsole|kitty|xterm|foot|wezterm|shell|console/],
    ["trash", /trash|recycl|waste/],
    ["mail", /mail|thunderbird|geary|evolution|kmail/],
    ["chat", /discord|telegram|signal|element|matrix|slack|irc|weechat|hexchat|chat|messenger|teams|zoom/],
    ["globe", /firefox|browser|chrom|brave|vivaldi|epiphany|librewolf|zen|web|internet|network|wi-?fi|dragnet|raven/],
    ["folder", /files|file manager|nemo|dolphin|thunar|nautilus|pcmanfm|folder|home|zaiac-fm/],
    ["archive", /\bark\b|engrampa|file-roller|peazip|7z|zip|tar|archive|compress/],
    ["video", /\bobs\b|kdenlive|shotcut|handbrake|celluloid|totem|video|cinema|movie|film|camera|cheese|snapshot|guvcview|gloam/],
    ["note", /music|audio|sound|player|spotify|vlc|rhythmbox|media|mpv|cava|grinder|tapedeck/],
    ["gamepad", /game|steam|lutris|retroarch|heroic|minecraft/],
    ["palette", /gimp|inkscape|krita|paint|graphic|image|photo|blender|draw|avvie/],
    ["calculator", /calc/],
    ["lock", /keepass|bitwarden|\bpass\b|password|keyring|seahorse|kleopatra|gpg|crypt|locket|vault|security|firewall/],
    ["clock", /clock|timer|alarm|calendar|hourglass|almanac|schedule|weather/],
    ["ai", /\bnox\b|ollama|lmstudio|llama|assistant/],
    ["gear", /setting|preferences|config|tuner|setup|control/],
    ["monitor", /monitor|htop|btop|system|task|resource|sysadmin|sonar/],
    ["disk", /disk|drive|storage|usb|bleach|siphon/],
    ["code", /vscode|vscodium|\bzed\b|neovim|nvim|\bvim\b|emacs|\bide\b|studio|creator|clion|pycharm|idea|builder|\bgit\b|meld|diff|debugger/],
    ["book", /okular|evince|zathura|calibre|foliate|\bman\b|help|manual|dictionary|wiki|ebook|library|strata/],
    ["document", /office|writer|document|text|editor|kate|notes|pdf|reader|libre|code|scribe/]
]

function kind(text) {
    const t = String(text || "").toLowerCase()
    for (const [name, re] of kinds) if (re.test(t)) return name
    return ""
}
