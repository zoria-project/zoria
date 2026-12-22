// SPDX-License-Identifier: MPL-2.0
// Integer milliseconds keep validation, display and output names consistent.
function millis(text) {
    const u = text.match(/^(?=\d)(?:(\d+)\s*h)?\s*(?:(\d+)\s*m(?:in)?)?\s*(?:(\d+)\s*s?)?$/i)      // 1h2m3s, 1m30, 90s: as links and people write it
    if (u && /[hms]/i.test(text)) return ((Number(u[1] || 0) * 60 + Number(u[2] || 0)) * 60 + Number(u[3] || 0)) * 1000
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
    const both = !to && from.match(/^(\S.*?)\s*[-–—]\s*(\S.*)$/)      // "1:30-2:45" in the first field
    if (both) { from = both[1]; to = both[2] }
    if (!from && !to) return { error: "Enter a start or end time" }
    const a = from ? millis(from) : 0
    const b = to ? millis(to) : null
    if (a < 0 || (b !== null && b < 0)) return { error: "Use seconds, mm:ss, hh:mm:ss or 1m30s" }
    if (b !== null && b <= a) return { error: "End must be after start" }
    const label = clock(a) + " – " + (b === null ? "end" : clock(b))
    return { error: "", label: label, duration: b === null ? "To end" : clock(b - a),
             section: "*" + a / 1000 + "-" + (b === null ? "inf" : b / 1000),
             suffix: " [" + label.replace(/:/g, "-") + "]" }
}

// the moment a link points at (YouTube's t=90 or t=1m30s, start= and end=, a media fragment #t=10,20): { from, to } as the
// fields show them, or null
function ofLink(url) {
    const at = name => { const m = String(url || "").match(new RegExp("[?&#]" + name + "=([^&#]+)", "i")); return m ? m[1] : "" }
    const t = (at("t") || at("start")).split(",")
    const a = t[0] ? millis(t[0]) : -1, b = t[1] || at("end") ? millis(t[1] || at("end")) : -1
    if (a <= 0 && b <= 0) return null
    return { from: a > 0 ? clock(a) : "", to: b > Math.max(0, a) ? clock(b) : "" }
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
