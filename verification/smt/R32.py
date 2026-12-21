"""Weighted blending of two coincident road grades preserves their common height."""

from z3 import And, Reals

height, weight_a, weight_b = Reals("height weight_a weight_b")


def blend(denominator):
    return (weight_a * height + weight_b * height) / denominator == height


domain = And(weight_a > 0, weight_b > 0)
claim = blend(weight_a + weight_b)
witness = And(weight_a != weight_b, height > 0)
mutant = blend(weight_a)
