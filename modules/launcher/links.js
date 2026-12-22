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
