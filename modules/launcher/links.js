.pragma library
// links.js — what Enter does with a link typed into the launcher. One that is there to be downloaded (a file, a torrent, a
// film's or a song's own page) is SIPHON's first and starts at once; any other page is the browser's first, SIPHON second.

const page = /^https?:\/\/[^\s/]+(?:[/?#]\S*)?$/i
const torrent = /^magnet:\?\S+$/i
const file = /^[^?#]*\/[^/?#]+\.(iso|img|zip|7z|rar|tar|tgz|gz|xz|zst|bz2|exe|msi|deb|rpm|appimage|flatpakref|pkg|apk|dmg|bin|pdf|epub|mp3|flac|ogg|opus|m4a|wav|mp4|mkv|webm|mov|avi|jpe?g|png|gif|webp|torrent)(?:[?#]\S*)?$/i
// pages that are one film, one song or one clip; a site's front page or a search on it is not
const media = [
    /^(?:(?:www|m|music)\.)?youtube\.com\/(?:watch\?|shorts\/.|live\/.)/i, /^youtu\.be\/./i, /^(?:www\.)?vimeo\.com\/\d/i,
    /^(?:www\.)?dailymotion\.com\/video\//i, /^(?:(?:www|m)\.)?twitch\.tv\/(?:videos\/\d|[^/]+\/clip\/.)/i, /^clips\.twitch\.tv\/./i,
    /^(?:www\.|m\.)?soundcloud\.com\/[^/?#]+\/(?!sets\b|tracks\b|albums\b|likes\b|reposts\b|popular-tracks\b)[^/?#]+/i,
    /^[^/.]+\.bandcamp\.com\/(?:track|album)\//i, /^(?:www\.)?tiktok\.com\/@[^/]+\/video\//i, /^archive\.org\/download\/./i,
]
const readers = /^(?:www\.)?github\.com\/[^/]+\/[^/]+\/blob\//i          // a page about a file, not the file

// what TRAWL takes for an address when it is typed (asAddress in its store.hpp); a path is not one here, it has a row of its own
const scheme = /^(?:[a-z][a-z0-9+.-]*:\/\/\S|(?:about|file|data|view-source):\S+$)/i
const machine = /^(?:localhost|[\w-]+\.localhost|\d{1,3}(?:\.\d{1,3}){3}|\[[0-9a-f:]+\])(?::\d+)?(?:[/?#]\S*)?$/i
const host = /^[\w\u00c0-\u1fff\u2c00-\u2fef\u3040-\ud7ff\uf900-\ufdff-]+(?:\.[\w\u00c0-\u1fff\u2c00-\u2fef\u3040-\ud7ff\uf900-\ufdff-]+)*\.[a-z\u00c0-\u1fff\u2c00-\u2fef\u3040-\ud7ff\uf900-\ufdff][\w\u00c0-\u1fff\u2c00-\u2fef\u3040-\ud7ff\uf900-\ufdff-]+(?::\d+)?(?:[/?#]\S*)?$/i          // letters of any script: no \p{L} in QML

function isAddress(s) { return scheme.test(s) || machine.test(s) || host.test(s) }
// the last rows of a search over everything: the page, when the words look like one ("node.js"), and always the search
function web(s) {
    const search = { kind: "web", name: "search the web for  “" + s + "”", q: s, words: true }
    return isAddress(s) ? [{ kind: "web", name: "open  " + s, q: s }, search] : [search]
}
function isLink(s) { return page.test(s) || torrent.test(s) }
function downloadable(s) {
    if (torrent.test(s)) return true
    if (!page.test(s)) return false
    const rest = s.replace(/^https?:\/\//i, "")
    return !readers.test(rest) && (file.test(rest) || media.some(m => m.test(rest)))
}
function results(s) {
    const web = { kind: "web", name: "Open in browser  ·  " + s, q: s }, get = { kind: "siphon", name: "Download with SIPHON  ·  " + s, q: s }
    return torrent.test(s) ? [get] : downloadable(s) ? [get, web] : [web, get]
}
