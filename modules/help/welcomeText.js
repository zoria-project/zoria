// welcomeText.js: every word of the welcome (modules/help/Welcome.qml). Change the words here and nothing else.
// A line holds about 90 letters. tests/test_welcome_text.py says when one is too long for its place.
.pragma library

const PAGES = ["Hello", "Look", "Wallpaper", "Make it yours", "How it works", "Why", "This machine"]

const HELLO = {
    greeting: { morning: "Good morning. This is ZORIA.", day: "Good afternoon. This is ZORIA.", evening: "Good evening. This is ZORIA.", night: "Still up? This is ZORIA." },
    lines: ["The future was cancelled. We kept the blueprints.", "Yesterday's vision of tomorrow becomes our present."],
    how: ["Seven short pages, in any order. Every choice shows at once", "behind this window, and every one can be taken back."],
    keysTitle: "where things are"
}
// the start of the key's label in the key sheet, the key when the sheet does not say, the name, what it is
const KEYS = [
    ["launcher", "Meta+Space", "launcher", "apps, files, windows, commands: one field for all of it"],
    ["control", "Meta+C", "CONTROL", "network, sound, light, power"],
    ["window overview", "Meta+W", "windows", "every window of this desktop at once"],
    ["desktops as a grid", "Meta+G", "grid", "the desktops, side by side"],
    ["settings (tuner)", "Meta+,", "SYSADMIN", "what the machine is doing, and what stopped"],
    ["speak", "Meta+M", "speak", "hold it, talk, let go: the words stand where you write"],
    ["this key sheet", "Meta+/", "every key", "the whole sheet, as bound now"]
]

const LOOK = { title: "What should it be?", line: "Each preset is a whole desktop, not a coat of paint: bar, windows, terminal, lock and login." }
const WALL = {
    title: "What do you want behind everything?", line: "The preset brings its own; take another and it stays through every preset.",
    living: "living: it moves, and rests on battery, behind a fullscreen window and while locked",
    colours: "take the shell's colours from it", moves: "let the living ones move"
}
// what the bundled pictures show, by the middle word of the file's name
const PLACES = {
    servers: "Server room", supper: "After the supper", teahouse: "Tea house", ridges: "Ridges", lab: "Workstation room", neon: "Neon in the rain",
    rooftop: "Rooftop", workshop: "Workshop", garden: "Garden", office: "Office, after hours", train: "Night train", cubicle: "Cubicle"
}
const SCENES = { "ghost-lowtown": "Low town", "redline-matrices": "Matrices, counted", "saccharin-marionette": "Marionette" }

const PARTS = {
    title: "Take it apart.", line: "A preset is eight parts; each can come from another one. Watch the desktop behind.",
    back: "What you took from elsewhere is listed in Settings, under My changes, one key back.",
    names: {
        structure: ["bar, dock, launcher", "Their shapes and places, the notices, the control panel"], palette: ["colours", "Every colour, and how much shows through"],
        type: ["letters", "The typefaces and their sizes"], motion: ["motion", "How things come and go, and how fast"],
        ambience: ["glow and grain", "Glow, grain, scanlines, the texture of the screen"], frame: ["window frames", "Borders, corners, shadows and the cursor"],
        toolkit: ["programs, icons", "Other programs' colours, the terminal, the lock"], language: ["desktop names", "What the desktops are called"]
    },
    small: { hare: "a rabbit on the desktop", snow: "snow", icons: "desktop icons", moves: "wallpapers that move", still: "less motion", large: "larger letters" },
    tryHint: "type here as you would in the launcher, then Enter", tries: ["todo tomorrow 14:30 dentist", "3*17", "timer 10m"]
}

const HOW = {
    title: "How it works", line: "Eight things, and you are at home.",
    points: [
        ["One field for everything.", "The launcher finds programs, windows and files, and counts. > runs a command, ; is the", "clipboard, : opens a panel, * finds a password."],
        ["One place for the machine's switches.", "CONTROL holds the network, sound, light and power, and the notices you missed.", ""],
        ["Desktops are rooms, not a pile.", "Meta+1 to 4 walks between them, with Shift the window comes along. Meta+G shows them all.", ""],
        ["Windows tell what they cost.", "Meta+I puts each window's load on the window itself. Meta+W lays them all out.", ""],
        ["The engine room is open.", "SYSADMIN shows the tasks, services, disks and network, and what stopped working.", ""],
        ["Its programs are its own.", "INDEX keeps files, WELES writes, TRAWL browses, LACQUER plays, NOX answers, STRATA keeps the", "day, SIPHON downloads, LOCKET holds the keys, SCRIM hangs the pictures."],
        ["Things can be wired together.", "PATCHBAY puts a cable between what happens and what is done about it.", ""],
        ["Somebody lives here.", "The rabbit has a burrow, a wardrobe and a mind of its own. It is not a metaphor.", ""]
    ]
}
const WHY = {
    title: "Why it is like this", line: "Light maximalism that works: one look, one way around, opinions from every desktop I have used.",
    points: [
        ["A time-leak, not a theme.", "The past had many futures. Each preset is one that did not happen,", "finished, and put to work today."],
        ["One look, worn by everything.", "Bar, windows, terminal, files, the lock, the login: a change goes", "through all of them, or it is not a change."],
        ["Your machine, and nobody else's.", "What you do stays here: the day, the voice, the assistant. Nothing is", "sent unless you send it."],
        ["Everything can be taken back.", "A preset, an edit, a part. What needs root is only written out;", "you are the one who runs it."],
        ["Take it apart.", "Parts from any preset, cables between programs, windows as files.", "There is no wrong way to hold it."],
        ["Not for everyone, on purpose.", "If you want a desktop you never notice, there are good ones.", "This one looks back at you."]
    ]
}
const MACHINE = {
    title: "What is here, and what is not yet.", line: "Everything works without the missing parts, only smaller.",
    whole: "Everything ZORIA relies on is installed.", bye: "The gate is open. >welcome brings this back."
}

const HARE = ["   ⣠⡄   ⢠⣄   ", "  ⢸⣿⣧   ⣼⣿⡇  ", "  ⢸⣿⣿⡄ ⢠⣿⣿⡇  ", "   ⢿⣿⡇ ⢸⣿⡿   ", "   ⣨⣿⣷⣶⣾⣿⣅   ", "  ⣾⣿⣿⣿⣿⣿⣿⣿⣷  ", " ⢸⣿⣟⠛⣿⣿⣿⠛⣻⣿⡇ ", " ⢸⣿⣿⣿⣿⢿⡿⣿⣿⣿⡇ ", "  ⠻⣿⣿⣷⣶⣾⣿⣿⠟  ", "    ⠉⠛⠛⠛⠉    "]

function place(file) {
    const m = /-([a-z]+)-quiet\.png$/.exec(file)
    return m && PLACES[m[1]] || file.replace(/\.png$/, "")
}
