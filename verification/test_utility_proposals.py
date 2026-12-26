"""Check the utility promotion table independently of the optional SysML CLI."""

import unittest

import check_utility_proposals as checker


class PromotionTests(unittest.TestCase):
    """Exercise the architecture parser and the complete promotion map."""

    def test_engine_plan(self):
        """Check all current suite links against the active Orion model."""
        self.assertEqual(checker.engine_plan(), {})

    def test_identifier_markup(self):
        """Accept plain and code identifiers, but reject incomplete spans."""
        link = "[Example](tests/Example.cpp)"
        expected = [("R401", "U201", "Example", "tests/Example.cpp")]
        for identifiers in ("R401 | U201", "`R401` | `U201`", "R401 | `U201`"):
            self.assertEqual(checker.promotion_rows(f"| {identifiers} label, {link} |"), expected)
        for identifiers in ("`R401 | U201", "R401 | U201`", "`R401 | U201`"):
            self.assertEqual(checker.promotion_rows(f"| {identifiers} {link} |"), [])


if __name__ == "__main__":
    unittest.main()
