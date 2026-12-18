#!/usr/bin/env fish
# zoria.fish — the `zoria` command for fish. The command itself is in the program (`zoriafs cli`, tools/fs/cli.hpp,
# ROADMAP 8.5): this finds the checkout's bin/zoriafs, or one on $PATH, and hands it the arguments. The installer's
# ~/.local/bin/zoria links here; completions/zoria.fish reads `zoria --completion-table`. ipc, log, kill and list are
# Quickshell's, aimed at this checkout's shell (what the separate `revish` command did).
set -l repo_root (realpath (dirname (realpath (status filename)))/..)
switch "$argv[1]"
    case ipc log kill list
        # Quickshell's own commands, aimed at this shell: zoria ipc call launcher toggle, zoria log
        exec qs -p "$repo_root" $argv
end
set -l fs_bin "$repo_root/bin/zoriafs"
if not test -x "$fs_bin"
    set fs_bin (command -s zoriafs)
end
if not test -x "$fs_bin"
    echo "zoria: bin/zoriafs is missing (run: sh scripts/build-fs.sh in $repo_root)" >&2
    exit 1
end
exec "$fs_bin" cli $argv
