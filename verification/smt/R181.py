"""An alternate feed cannot deliver beyond spare capacity."""

from z3 import And, If, Ints

request, spare = Ints("request spare")
grant = If(request <= spare, request, spare)

domain = And(request >= 0, spare >= 0)
claim = And(grant <= request, grant <= spare)
witness = request == spare
mutant = request <= spare
