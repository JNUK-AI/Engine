"""A continuous sampled lower route is necessary for suppressing a deck railing return."""

from z3 import And, BitVecs, Implies

# Bit i records a support test at one of eight stations along the return.
supported, lower = BitVecs("supported lower", 8)


def justified(mask):
    removed = (supported & lower & mask) == mask
    return Implies(removed, And(supported == 255, lower == 255))


domain = supported != 0
claim = justified(255)
witness = And(supported == 255, lower == 255)
mutant = justified(129)
