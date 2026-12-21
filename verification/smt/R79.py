"""Only an explicit conversion can credit a class different from the source."""

from z3 import And, Bool, If, Implies, Ints, Not

source, product, receiving, offered = Ints("source product receiving offered")
converted = Bool("converted")
domain = And(source != product, offered > 0)
routed = If(converted, product, source)
accepted = If(receiving == routed, offered, 0)
claim = And(
    Implies(And(accepted > 0, receiving != source), converted),
    Implies(And(Not(converted), receiving == source), accepted == offered),
    Implies(And(converted, receiving == product), accepted == offered),
)
witness = And(Not(converted), receiving == source)
mutant = Implies(And(receiving == product, offered > 0), converted)
