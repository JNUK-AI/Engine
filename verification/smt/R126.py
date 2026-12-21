"""A receiving space limit leaves the unaccepted lift volume upstream."""

from z3 import And, If, Ints

stock, request, space = Ints("stock request space")
domain = And(stock >= request, request > space, space >= 0)
grant = If(request <= space, request, space)
claim = And(grant == space, stock - grant >= request - space)
witness = stock == request
mutant = stock - request >= request - space
