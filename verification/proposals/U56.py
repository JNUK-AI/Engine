"""Captured volume fits both standing water and receiver space."""

from z3 import And, If, Ints

standing, room = Ints("standing room")
grant = If(standing <= room, standing, room)

domain = And(standing >= 0, room >= 0)
claim = And(grant <= standing, grant <= room)
witness = standing == room
mutant = standing <= room
