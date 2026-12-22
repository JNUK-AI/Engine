"""Conversion and accepted returns cancel when pending water is included."""

from z3 import And, Ints

feed, product, due, process, delivered, queued, lost, accepted = Ints(
    "feed product due process delivered queued lost accepted")
closingFeed = feed - process + accepted
closingProduct = product + process - delivered
consumed = delivered - queued - lost
expired = due - accepted
closing = closingFeed + closingProduct + queued

domain = And(feed >= process, process >= 0, product >= delivered, delivered >= queued + lost,
             queued >= 0, lost >= 0, due >= accepted, accepted >= 0)
claim = feed + product + due == closing + consumed + lost + expired
witness = And(queued > 0, lost > 0, process > 0, accepted > 0)
mutant = feed + product + due == closing - queued + consumed + lost + expired
