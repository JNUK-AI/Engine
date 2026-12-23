"""Fractional carry preserves the exact scaled return across division."""

from z3 import And, Ints, Not

volume, fraction, carry = Ints("volume fraction carry")

domain = And(volume >= 0, fraction >= 0, fraction <= 10000, carry >= 0, carry < 10000)
claim = ((volume*fraction+carry)/10000)*10000+(volume*fraction+carry)%10000 == volume*fraction+carry
witness = volume >= 0
mutant = (volume*fraction)/10000*10000 == volume*fraction+carry
