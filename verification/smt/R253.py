"""A partial delivery cannot authorise returns on the full request."""

from z3 import And, Ints

request, grant = Ints("request grant")

domain = And(grant > 0, request > grant)
claim = grant * 4 / 5 <= grant
witness = request >= 0
mutant = request * 4 / 5 <= grant
