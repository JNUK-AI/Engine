"""An internal transfer cancels from a two-store balance with external delivery."""

from z3 import And, Ints

a, b, q, d = Ints("opening_a opening_b transfer delivery")
incoming, leak, discharge = Ints("incoming leak discharge")
limit = 2**63 - 1
closing_a = a - q - leak + incoming
closing_b = b - d - discharge + q
outputs = d + leak + discharge

domain = And(
    a <= limit, b <= limit, q >= 0, d >= 0, leak >= 0, discharge >= 0,
    incoming >= 0, incoming <= limit, q + leak <= a, d + discharge <= b,
    closing_a <= limit, closing_b <= limit,
)
claim = And(closing_a >= 0, closing_b >= 0, closing_a + closing_b + outputs == a + b + incoming)
witness = And(q > 0, d > 0, leak > 0, discharge > 0, incoming > 0, b == d + discharge)
mutant = closing_a + (closing_b - q) + outputs == a + b + incoming
