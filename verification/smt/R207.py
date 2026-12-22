"""One fractional share belongs to either a queue or a disconnection."""

from z3 import And, Bool, If, Ints, Or

delivery, share, carry, scaled = Ints("delivery share carry scaled")
connected = Bool("connected")
whole = (scaled + carry) / 10000
residual = (scaled + carry) % 10000
queued = If(connected, whole, 0)
disconnected = If(connected, 0, whole)
consumed = delivery - whole

domain = And(delivery >= 0, share >= 0, share <= 10000, carry >= 0, carry < 10000,
             scaled == delivery * share, scaled >= 0, scaled <= 10000 * delivery)
claim = And(consumed >= 0, queued + disconnected + consumed == delivery,
            Or(queued == 0, disconnected == 0),
            (queued + disconnected) * 10000 + residual == scaled + carry)
witness = And(delivery == 2, share == 8000, carry == 0)
mutant = queued + disconnected + consumed + whole == delivery
