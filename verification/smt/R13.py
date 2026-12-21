"""Rejected or dry-run edit batches cannot alter revision or history."""

from z3 import And, Bools, If, Implies, Ints, Not, Or

requested, revision, count, history = Ints("requested revision count history")
valid, busy, dry = Bools("valid busy dry")


def safe(limit):
    commit = And(requested == revision, count <= limit, valid, Not(busy), Not(dry))
    after = If(commit, revision + 1, revision)
    depth = If(And(commit, history < 64), history + 1, history)
    rejected = Or(requested != revision, count > 64, Not(valid), busy, dry)
    return Implies(rejected, And(after == revision, depth == history))


domain = And(revision >= 0, count > 0, history >= 0, history <= 64)
claim = safe(64)
witness = And(count == 64, requested == revision, valid, Not(busy), dry)
mutant = safe(65)
