"""Successful persistence can target only the launch project."""

from z3 import And, Bools, If, Implies, Ints

launch, supplied = Ints("launch_path supplied_path")
explicit, save = Bools("explicit save")


def confined(allow_override):
    path = If(And(allow_override, supplied > 0), supplied, launch)
    write = And(save, explicit, path > 0)
    return Implies(write, And(path == launch, launch > 0))


domain = And(launch >= 0, supplied >= 0)
claim = confined(False)
witness = And(save, explicit, launch > 0, supplied != launch)
mutant = confined(True)
