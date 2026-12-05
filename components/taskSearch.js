// Pure keyboard search shared by TASKS and its offscreen regression tests.
function advance(buffer, ch, names, selectedIndex) {
    ch = ch.toLowerCase();
    var repeating = buffer.length > 0 && buffer.split("").every(function(c) { return c === ch; });
    var next = repeating ? ch : buffer + ch;
    var query = repeating ? ch : next;
    var start = repeating ? (selectedIndex + 1) % names.length : 0;
    for (var i = 0; i < names.length; i++) {
        var index = (start + i) % names.length;
        if (names[index].toLowerCase().indexOf(query) >= 0)
            return { buffer: next, index: index };
    }
    return { buffer: next, index: selectedIndex };
}
