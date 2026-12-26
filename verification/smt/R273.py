"""A pad smaller than the required area cannot qualify by footprint alone."""

from z3 import And, Ints

pad, need = Ints("pad need")

domain = And(pad >= 0, need > pad)
claim = need - pad > 0
witness = pad >= 0
# Relax the guard on need > pad.
mutant_domain = And(pad >= 0, need >= pad)
