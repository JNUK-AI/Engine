"""A full receiver rejects the entire pending offer."""

from z3 import And, If, Ints

queued, space = Ints("queued space")

domain = And(queued > 0, space == 0)
claim = queued - If(queued < space, queued, space) == queued
witness = queued == 1
mutant = queued - queued == queued
