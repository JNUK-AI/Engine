"""One surviving parallel path preserves reachability."""

from z3 import And, Bools, Implies, Not, Or

source, direct, first, second = Bools("source direct first second")
bypass = And(first, second)
domain = Or(source, Not(source))
connected = And(source, Or(direct, bypass))
claim = And(Implies(And(source, bypass), connected),
            Implies(And(source, direct), connected),
            Implies(And(Not(direct), Not(bypass)), Not(connected)),
            Implies(Not(source), Not(connected)))
witness = And(source, Not(direct), bypass)
mutant = Implies(And(source, bypass), And(source, direct, bypass))
