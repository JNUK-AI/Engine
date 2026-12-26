"""The baseline retains its opening stock after an isolated trial."""

from z3 import And, Ints

opening,used = Ints("opening used")
trial = opening-used

domain = And(opening>=used,used>=0)
claim = trial+used==opening
witness = And(used>0, trial>0)
mutant = trial==opening
