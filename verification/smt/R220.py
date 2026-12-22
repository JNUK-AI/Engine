"""A displayed reading requires the installed run, active session and completed tick."""

from z3 import And, Bools, Implies, Ints

installed, session = Bools("installed session")
captured, current = Ints("captured current")
display = And(installed, session, captured == current, current > 0)

domain = And(captured >= 0, current >= 0)
claim = Implies(display, And(installed, session, captured > 0, captured == current))
witness = display
mutant = Implies(And(session, current > 0), And(installed, captured == current))
