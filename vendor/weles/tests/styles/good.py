#!/usr/bin/env python3
"""A module, with text = like this."""
from __future__ import annotations

import os
from sys import argv

__all__ = ["spam"]
LIMIT = 3


# above a function
@decorator
def spam(a, b=3, *args, c: int = 4, **kw) -> int:
    """Text."""
    if a is not None and b != 4:
        return -a
    items = [1, 2, 3][1:2]
    x = {"a": 1, "b": lambda k: k}
    print("a", end="")
    return x[a] if a else items[-1]


class Thing(Base):
    """A thing."""

    size: int = 3

    def one(self):
        def inner():
            return 1
        return inner

    @staticmethod
    def two(a):
        return f"{a!r:>10} = {a}"

    @classmethod
    def three(cls):
        for i in range(3):
            yield i
        long_call(
            a=1,
            b=2,
        )


if __name__ == "__main__":
    spam(1)
