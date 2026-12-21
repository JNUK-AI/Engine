"""Missing parameter documentation prevents a declaration from passing the source gate."""

from z3 import And, BitVecs, Implies

required, documented = BitVecs("required documented", 32)
missing = required & ~documented


def covers(mask):
    return Implies((missing & mask) == 0, (required | documented) == documented)


domain = required != 0
claim = covers(0xFFFFFFFF)
witness = And(missing == 0, required != documented)
mutant = covers(0x7FFFFFFF)
