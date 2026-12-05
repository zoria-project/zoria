"""remove-kde-integration: the KDE cleanup (revish-helper kde-cleanup)."""
from _helper import call


def clean(text, kind):
    return call("kde.clean", text, kind)
