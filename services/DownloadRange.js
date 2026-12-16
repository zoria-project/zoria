// SPDX-License-Identifier: MPL-2.0
// Integer milliseconds keep validation, display and output names consistent.
function millis(text) {
    const m = text.match(/^(?:(?:(\d+):)?(\d+):)?(\d+)(?:[.,](\d{1,3}))?$/)
    if (!m || (m[2] && Number(m[3]) >= 60) || (m[1] && Number(m[2]) >= 60)) return -1
    const n = ((Number(m[1] || 0) * 60 + Number(m[2] || 0)) * 60 + Number(m[3])) * 1000
            + Number(((m[4] || "") + "000").slice(0, 3))
    return Number.isSafeInteger(n) ? n : -1
}

function clock(ms) {
    const pad = n => n < 10 ? "0" + n : String(n)
    const seconds = Math.floor(ms / 1000)
    const fraction = ms % 1000 ? "." + String(1000 + ms % 1000).slice(1).replace(/0+$/, "") : ""
    return (seconds >= 3600 ? Math.floor(seconds / 3600) + ":" : "")
        + pad(Math.floor(seconds / 60) % 60) + ":" + pad(seconds % 60) + fraction
}

function parse(from, to) {
    from = String(from || "").trim()
    to = String(to || "").trim()
    if (!from && !to) return { error: "Enter a start or end time" }
    const a = from ? millis(from) : 0
    const b = to ? millis(to) : null
    if (a < 0 || (b !== null && b < 0)) return { error: "Use seconds, mm:ss or hh:mm:ss.sss" }
    if (b !== null && b <= a) return { error: "End must be after start" }
    const label = clock(a) + " – " + (b === null ? "end" : clock(b))
    return { error: "", label: label, duration: b === null ? "To end" : clock(b - a),
             section: "*" + a / 1000 + "-" + (b === null ? "inf" : b / 1000),
             suffix: " [" + label.replace(/:/g, "-") + "]" }
}

function mediaCommand(dir, job) {
    const audio = job.mode === "audio"
    const clip = job.clip
    const out = "%(title).180B" + (clip ? clip.suffix : "") + ".%(ext)s"
    const args = ["yt-dlp", "--progress", "--newline", "--no-colors", "--no-playlist", "-P", dir, "-o", out,
                  "--progress-template", "download:PROG %(progress._percent_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress._total_bytes_str)s",
                  "--print", "before_dl:TITLE %(title)s", "--print", "after_move:FILE %(filepath)s"]
    if (clip) {
        args.push("--download-sections", clip.section)
        args.push("--force-keyframes-at-cuts")
        if (audio) args.push("-f", "bestaudio/best")
    }
    if (audio) args.push("-x", "--audio-format", "mp3")
    args.push(job.url)
    return args
}
