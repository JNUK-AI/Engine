"""Unknown tools cannot execute and notifications cannot produce replies."""

from z3 import And, Bools, Implies, Not, Or

known, has_id, valid, negotiated = Bools("known has_id valid negotiated")


def protocol(dispatch):
    execute = And(negotiated, valid, dispatch)
    reply = And(has_id, Or(execute, Not(valid), Not(known)))
    return And(Implies(Not(known), Not(execute)), Implies(Not(has_id), And(Not(reply), Not(execute))))


domain = Or(valid, has_id)
claim = protocol(And(known, has_id))
witness = And(known, has_id, valid, negotiated)
mutant = protocol(has_id)
