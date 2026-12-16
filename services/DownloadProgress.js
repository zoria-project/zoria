// SPDX-License-Identifier: MPL-2.0
// Individual streams can reach 100% before merging or writing the final file.
function fraction(value, status) {
    if (status === "done") return 1
    if (value === null || value === undefined || value === "" || !isFinite(Number(value)) || Number(value) < 0) return -1
    return Math.min(0.99, Number(value))
}

function parse(line) {
    let m = line.match(/^PROG\s+([^|]*)\|([^|]*)\|([^|]*)\|(.*)$/)
    if (m) {
        const n = m[1].match(/(\d+(?:[.,]\d+)?)%/)
        const clean = s => /^(NA|N\/A|Unknown)$/i.test(s.trim()) ? "" : s.trim()
        return { pct: n ? fraction(Number(n[1].replace(",", ".")) / 100) : -1,
                 speed: clean(m[2]), eta: clean(m[3]), size: clean(m[4]) }
    }
    m = line.match(/\[#\w+\s+[^/]+\/([^ (\]]+)(?:\((\d+)%\))?.*?\]/)
    if (m) {
        const speed = line.match(/\bDL:([^\s\]]+)/)
        const eta = line.match(/\bETA:([^\s\]]+)/)
        return { pct: m[2] ? fraction(Number(m[2]) / 100) : -1, size: m[1],
                 speed: speed ? speed[1] + "/s" : "", eta: eta ? eta[1] : "" }
    }
    m = line.match(/^#*\s*(\d+(?:[.,]\d+)?)%$/)
    return m ? { pct: fraction(Number(m[1].replace(",", ".")) / 100) } : null
}
