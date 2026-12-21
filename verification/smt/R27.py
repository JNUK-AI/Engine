"""A ceiling strike stops ascent and prevents an airborne relaunch."""

from z3 import And, If, Implies, Q, Reals

height, support, velocity, ceiling = Reals("height support velocity ceiling")
predicted = height - (velocity + Q(4905, 60000)) / 60
hit = predicted >= ceiling


def stop(clamp):
    speed = If(And(hit, clamp), 0, velocity + Q(981, 6000))
    airborne = If(hit, ceiling > support, predicted > support)
    return Implies(hit, And(speed == 0, airborne))


domain = And(support < height, height < ceiling, velocity < 0)
claim = stop(True)
witness = hit
mutant = stop(False)
