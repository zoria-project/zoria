pragma Singleton
// ShellLock.qml — the shell's own lock screen (PRESETS D44; GHOST's identity scan, config.lockScan): it holds the session
// lock itself (modules/lock/LockScreen.qml, ext-session-lock) and asks PAM for the password. Every other preset, and
// every case where this cannot take the lock, uses hyprlock (scripts/labwc-lock.sh asks here first).
//
// PAM is started only when Enter is pressed, with the password already typed, and answered at once: a conversation left
// unanswered counts as a failed login, and three of those make pam_faillock refuse even the right password for ten
// minutes. What was typed lives in `entry` until then and nowhere else: never in the IPC state, a log or a file.
//
// The lock survives the shell: a reload keeps it (PersistentProperties), a crash leaves the compositor locked and a mark
// in the runtime directory, and the next shell locks again from it before anything else.
// Tests (ZORIA_TEST and ZORIA_TEST_LOCK_PASSWORD, both set only by tests/lock_session.py; the session scripts refuse
// to run with ZORIA_TEST) check against that test password instead of PAM, so a test never talks to PAM.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.Pam
import qs.config

Singleton {
    id: root

    readonly property bool scan: Config.lockScan
    readonly property bool locked: kept.locked
    property bool secure: false                   // the compositor confirmed it (LockScreen sets it)
    property bool gaveUp: false                   // asked to lock, the compositor never confirmed: hyprlock takes over
    property string phase: "idle"                 // idle, typing, check, fail, ok
    property int attempts: 0
    property string message: ""                   // PAM's own words when it has some (a locked account), else ""
    property real lockedAt: 0
    property bool taken: false                    // a lock taken over from a shell that crashed or was reloaded
    property string entry: ""
    property string pending: ""                   // the password between Enter and PAM's question
    readonly property bool testAuth: Quickshell.env("ZORIA_TEST") === "1" && (Quickshell.env("ZORIA_TEST_LOCK_PASSWORD") || "") !== ""
    readonly property string markPath: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/zoria-locked"

    PersistentProperties {                        // a reload of the shell keeps the lock (and when it began)
        id: kept
        reloadableId: "zoriaLock"
        property bool locked: false
        property real since: 0
    }

    FileView {                                    // the mark a crash leaves: read once, at the start
        id: mark
        path: root.markPath
        blockLoading: true
        printErrors: false
    }

    Component.onCompleted: {
        if (!kept.locked && String(mark.text()).trim() === "locked") {
            kept.since = Date.now()
            kept.locked = true
        }
        lockedAt = kept.since
        if (kept.locked) { taken = true; confirm.restart() }      // no one waits for the answer here: see confirm
    }

    // Lock now (scripts/labwc-lock.sh through IPC, Super+L, idle, before sleep). False: not this preset's lock, use
    // hyprlock. Already locked: true, nothing more.
    function lock(): bool {
        if (kept.locked) {
            // asked again in the half second between the right password and the desktop: it stays locked
            if (phase === "ok") {
                release.stop()
                reset()
                kept.since = Date.now()
                lockedAt = kept.since
            }
            return true
        }
        if (!scan) return false
        reset()
        gaveUp = false
        kept.since = Date.now()
        lockedAt = kept.since
        kept.locked = true
        mark.setText("locked\n")
        confirm.restart()
        return true
    }

    function type(text) {
        if (!kept.locked || phase === "check" || phase === "ok") return
        if (phase === "fail") phase = "idle"
        entry += text
        phase = entry === "" ? "idle" : "typing"
    }
    function backspace() {
        if (phase === "check" || phase === "ok") return
        entry = entry.slice(0, -1)
        phase = entry === "" ? "idle" : "typing"
    }
    function clearEntry() {
        if (phase === "check" || phase === "ok") return
        entry = ""
        phase = "idle"
    }

    function submit() {
        if (!kept.locked || phase === "check" || phase === "ok" || entry === "") return
        const typed = entry
        entry = ""
        message = ""
        phase = "check"
        if (testAuth) {
            testCheck.ok = typed === Quickshell.env("ZORIA_TEST_LOCK_PASSWORD")
            testCheck.restart()
            return
        }
        pending = typed
        if (!pam.start()) {
            pending = ""
            failed("")
        }
    }

    function succeeded() {
        pending = ""
        phase = "ok"
        attempts = 0
        release.restart()
    }
    function failed(why) {
        if (phase !== "check") return             // an error and its completion are one attempt
        pending = ""
        attempts += 1
        message = why || ""
        phase = "fail"
        settle.restart()
    }
    function reset() {
        entry = ""
        pending = ""
        message = ""
        phase = "idle"
        attempts = 0
    }

    PamContext {
        id: pam
        config: "login"                           // what hyprlock's own PAM file includes
        onPamMessage: {
            if (responseRequired) {
                if (root.pending !== "") {
                    const p = root.pending
                    root.pending = ""
                    respond(p)
                } else {
                    abort()                       // a second question (no second factor here): no answer, no guess
                }
            } else if (messageIsError) {
                root.message = message
            }
        }
        onCompleted: result => {
            if (result === PamResult.Success) root.succeeded()
            else root.failed(result === PamResult.MaxTries ? "too many attempts" : root.message)
        }
        onError: error => root.failed("")
    }

    Timer {                                       // tests only: the same pause as PAM's, then the verdict
        id: testCheck
        property bool ok: false
        interval: 600
        onTriggered: ok ? root.succeeded() : root.failed("")
    }
    Timer {                                       // IDENTITY CONFIRMED for half a second, then the desktop
        id: release
        interval: 550
        onTriggered: {
            kept.locked = false
            root.secure = false
            root.phase = "idle"
            mark.setText("")
            if (root.reloadAfter) {                // the mark is cleared on disk first, or the next shell would lock again
                mark.waitForJob()
                root.reloadAfter = false
                Quickshell.reload(root.reloadHard)
                root.reloadHard = false
            }
        }
    }
    Timer {                                       // NO MATCH stays a moment, then the field is ready again
        id: settle
        interval: 1400
        onTriggered: if (root.phase === "fail") root.phase = "idle"
    }
    Timer {                                       // the compositor never confirmed: let go, hyprlock locks instead
        id: confirm
        interval: 4000
        onTriggered: if (kept.locked && !root.secure) {
            root.gaveUp = true
            kept.locked = false
            mark.setText("")
            if (root.taken) Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/labwc-lock.sh")])
            root.taken = false
        }
    }

    // A reload while locked waits for the unlock: a hard one (a preset switch, a scheduled one too) makes every object anew,
    // the lock with it, and the compositor would see it let go. Everything that reloads the shell comes through here.
    property bool reloadAfter: false
    property bool reloadHard: false
    function reload(hard) {
        if (kept.locked) { reloadAfter = true; reloadHard = reloadHard || hard; return }
        Quickshell.reload(hard)
    }

    function state(): string {
        return JSON.stringify({ scan: scan, locked: kept.locked, secure: secure, gaveUp: gaveUp, phase: phase, attempts: attempts,
                                message: message, since: kept.since, reloadAfter: reloadAfter })
    }
}
