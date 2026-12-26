"""A paired capture cancels across surface and pipe stocks."""

from z3 import And, Ints

surface, pipes, capture = Ints("surface pipes capture")

domain = And(surface >= capture, capture >= 0, pipes >= 0)
claim = surface - capture + pipes + capture == surface + pipes
witness = And(capture > 0, pipes == 0)
mutant = surface - capture + pipes == surface + pipes
