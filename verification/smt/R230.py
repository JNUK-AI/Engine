"""Nearest rank p95 leaves at most five percent above its rank."""

from z3 import And, Int

n = Int("n")
rank = n - n / 20
domain = n > 0
claim = And(20 * rank >= 19 * n, 20 * (rank - 1) < 19 * n)
witness = n == 40
mutant = 20 * (rank - 1) >= 19 * n
