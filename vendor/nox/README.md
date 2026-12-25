# NOX

**N**ative **O**rchestrator of e**X**ecution: an agent that runs on your own computer, on your own models, and asks before it changes anything. One Qt 6 program in C++, no Python, no account.

- **Local first.** It talks to `llama-server` or Ollama on this machine or your own network. An address anywhere else is refused until you allow it on three screens in a row, and one click takes that back.
- **Your models, wherever they are.** The usual folders are looked in by themselves; for any other, click the model's name: *Add a folder with models...* or *Add a model file...*.
- **You decide.** Changing a file, running a command, leaving its folder: each waits for your click, with the change shown. Every level can be set to ask, allow or never. Commands run in a sandbox without network (bubblewrap). What you allowed is in a journal, a plain text file.
- **You see the work**, four ways: its tasks as a network, the files it read and changed (a click shows a file's text and what changed in it), the flow of tokens in and out, and the matrices one layer of your model multiplies by, drawn to scale from the model's own file.
- **You can speak.** Hold the microphone in the field, or Ctrl+M, and say it; let go, and your words stand in the field for you to read and send. [whisper.cpp](https://github.com/ggml-org/whisper.cpp) writes them down on this computer, the sound never touches the disk, and what NOX may do is still answered by a click only.
- **It lets go.** A model NOX started leaves memory after ten idle minutes and comes back with your next message.

The walk through the matrices is a drawing, hundreds of times slower than the machine, and says so. The sizes, the pace and the counts are the server's. When a server does not say what its model is made of, nothing is drawn.

## Build

    sh build.sh        # needs Qt 6 (base), pkg-config, a C++20 compiler
    ./install.sh       # for you alone, without root; --uninstall takes it away

`bubblewrap` is needed for commands; without it NOX still reads and changes files. To speak, NOX needs PipeWire (`pw-record`), `whisper-cli` and a speech model of whisper.cpp in `~/.local/share/whisper`; `ggml-large-v3-turbo-q5_0.bin` (574 MB) understands many languages, the small ones little but English. `nox --help` lists what a desktop can ask of it. In [ZORIA](https://github.com/zoria-project/zoria) NOX also sees the desktop and can act on it, one approved action at a time: windows, programs, looks and new colours, timers, sound, downloads.

In CODE it is told which compilers, shells and tools are installed, and has tools of its own for gcc, clang, fish and Python beside bash; a file can be checked for mistakes without running it.

Tests: `python3 -m unittest discover tests`. They use a stand-in for the model server; no model is started.

MPL-2.0.
