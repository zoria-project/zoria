import QtQuick
import QtTest
import "../../services/DownloadRange.js" as Range
import "../../services/PresetMemory.js" as Memory
import "../../services/DownloadProgress.js" as Progress
import "../../modules/desktop"

TestCase {
    name: "DesktopUpdates"
    when: windowShown
    visible: true
    width: 200
    height: 200
    HareSprite { id: rabbit }
    function test_rabbit() {
        rabbit.play("dance")
        compare(rabbit.pose, "dance")
        tryVerify(() => rabbit.frame >= 2, 1500)
        rabbit.sleeping = true
        compare(rabbit.pose, "settle")
        rabbit.play("walk")
        compare(rabbit.pose, "settle")
        rabbit.still = true
        compare(rabbit.pose, "rest")
        compare(rabbit.recline, 10)
    }
    function test_siphon_clip() {
        const r = Range.parse("41:55.7", "43:18")
        compare(r.section, "*2515.7-2598")
        compare(r.duration, "01:22.3")
        compare(Range.parse("2515,700", "2598").suffix, r.suffix)
        compare(Range.parse("", "0:12").section, "*0-12")
        compare(Range.parse("1:00:02.003", "").section, "*3602.003-inf")
        for (const pair of [["", ""], ["0", "0"], ["5","4"], ["-1",""], ["01:60",""],
                            ["1:60:00",""], ["0.0001",""], ["abc", "4"], ["1;echo","3"]])
            verify(!!Range.parse(pair[0],pair[1]).error)
        const job = { url: "https://example.org/a?x=3&y=4", mode: "auto" }
        const full = Range.mediaCommand("/tmp", job)
        verify(!full.includes("--download-sections"))
        job.clip = r
        const video = Range.mediaCommand("/tmp", job)
        compare(video[video.indexOf("--download-sections") + 1], r.section)
        verify(video.includes("--force-keyframes-at-cuts"))
        verify(video[video.indexOf("-o") + 1].includes(r.suffix))
        compare(video[video.length - 1], job.url)
        job.mode = "audio"
        const audio = Range.mediaCommand("/tmp", job)
        verify(audio.includes("mp3") && audio.includes(r.section))
        verify(audio.includes("--force-keyframes-at-cuts"))
    }
    function test_progress() {
        compare(Progress.parse("### 14,5%").pct, 0.145)
        compare(Progress.parse("PROG  38.2%|2MiB/s|00:12|32MiB").pct, 0.382)
        compare(Progress.parse("PROG NA|NA|NA|NA").pct, -1)
        const aria = Progress.parse("[#ab12 1MiB/2MiB(50%) CN:2 DL:4MiB ETA:1s]")
        compare(aria.pct, 0.5)
        compare(aria.speed, "4MiB/s")
        compare(Progress.parse("#### 100%").pct, 0.99)
        compare(Progress.fraction(0.5, "done"), 1)
        compare(Progress.fraction(1, "failed"), 0.99)
        compare(Progress.parse("TITLE A song"), null)
    }
    function test_presets() {
        const a = { name: "A", values: { "config.barHeight": 38 } }
        const b = { name: "B", values: { "config.barHeight": 50 } }
        function change(n) {
            return [{ id: "config.barHeight", item: {target:"config"}, now:n },
                    { id: "config.dockPins", item: {target:"config",noPreset:true}, now:["app"] }]
        }
        let m = Memory.remember({}, "A", change(44))
        compare(Memory.resolve(m,b)["config.barHeight"], 50)
        m = JSON.parse(JSON.stringify(Memory.remember(m, "B", change(52))))
        compare(Memory.resolve(m,a)["config.barHeight"], 44)
        verify(!("config.dockPins" in Memory.resolve(m,a)))
        m = Memory.remember(m, "A", [])
        compare(Memory.resolve(m,a)["config.barHeight"], 38)
        compare(Memory.resolve(m,b)["config.barHeight"], 52)
    }
}
