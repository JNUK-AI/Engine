"""Roof and remaining exposed area partition the footprint."""

from z3 import And, Ints

footprint, roof = Ints("footprint roof")
exposed = footprint - roof

domain = And(footprint >= roof, roof >= 0)
claim = And(exposed >= 0, exposed + roof == footprint)
witness = footprint > roof
mutant = exposed == footprint
