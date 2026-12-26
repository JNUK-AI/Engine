"""A fresh session keeps the selected value when the next selection changes."""

from z3 import And, If, Ints

selection, following, frozen = Ints("selection following frozen")
domain = And(selection >= 0, following >= 0, frozen == selection)
claim = If(selection == following, following, frozen) == selection
witness = following != selection
mutant = following == selection
